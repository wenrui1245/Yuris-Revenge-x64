// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#include "always.h"
#include "audbag.h"
#include "ccfile.h"
#include <windows.h>
#include <string.h>
#include <stdlib.h>
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
#include <map>
#include <string>
#include <vector>

// ID slots are allocated on sound registration and never reorder the sorted IDX.
struct LooseAudioTable {
	struct Sample {
		int id;
		AudioIDXEntry entry;
	};
	struct Less {
		bool operator()(std::string const& a, std::string const& b) const {
			return _stricmp(a.c_str(), b.c_str()) < 0;
		}
	};
	using Table = std::map<std::string, Sample, Less>;
	Table names;
	std::vector<Table::value_type *> slots;

	int Register(char const *name, int base)
	{
		if (!name[0] || strlen(name) > MAX_PATH - 5 || strpbrk(name, "\\/:")) return -1;
		std::string key(name);
		auto found = names.find(key);
		if (found != names.end()) return found->second.id;
		if (slots.size() >= static_cast<size_t>(INT_MAX - base)) return -1;
		const std::string path = key + ".wav";
		if (!CCFileClass(path.c_str()).Is_Available(0)) return -1;
		const int id = base + static_cast<int>(slots.size());
		auto pos = names.emplace(key, Sample{id, {}}).first;
		strncpy_s(pos->second.entry.Name, name, _TRUNCATE);
		slots.push_back(&*pos);
		return id;
	}
};
#endif

// FUNCTION: GAMEMD 0x004011B0
AudioIDXEntry * __fastcall AudioIDXData::GetEntry(int index)
{
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	if (index < 0) return nullptr;
	if (index >= SampleCount) {
		const auto slot = static_cast<size_t>(index - SampleCount);
		return Loose && slot < Loose->slots.size() ? &Loose->slots[slot]->second.entry : nullptr;
	}
#endif
	return &Samples[index];
}

// FUNCTION: GAMEMD 0x004011C0
AudioIDXData * __fastcall AudioIDXData::Create(char const * filename, char const * path)
{
	AudioIDXData * idx;
	char name[260];
	char * ext;
	struct {
		unsigned Magic;
		unsigned Version;
		int Count;
	} header;

	idx = new AudioIDXData;
	memset(idx, 0, sizeof(AudioIDXData));
	strcpy(name, filename);

	if ((ext = strrchr(name, '.'))) {
		*ext = 0;
	}
	strcat(name, ".idx");

	CCFileClass idxFile(name);

	if (!idxFile.Is_Available(0)) {
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
		return idx; // A loose-only sound set needs no empty BAG/IDX pair.
#else
		goto fail;
#endif
	}

	if ((ext = strrchr(name, '.'))) {
		*ext = 0;
	}
	strcat(name, ".bag");

	idx->BagFile = new CCFileClass(name);

	if (!idx->BagFile->Is_Available(0)) {
		goto fail;
	}

	idxFile.Open(FileClass::READ);
	idx->BagFile->Open(FileClass::READ);

	if (idxFile.Read(&header, 12) != 12) {
		goto fail;
	}

#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	if (header.Count < 0 || header.Count > INT_MAX / int(sizeof(AudioIDXEntry))) goto fail;
#endif
	idx->SampleCount = header.Count;

	if (idx->SampleCount > 0) {
		idx->Samples = new AudioIDXEntry[idx->SampleCount];
		memset(idx->Samples, 0, idx->SampleCount * sizeof(AudioIDXEntry));

		if (header.Version == 1) {
			int i;
			for (i = 0; i < idx->SampleCount; i++) {
				if (idxFile.Read(&idx->Samples[i], 0x20) != 0x20) {
					goto fail;
				}
				idx->Samples[i].ChunkSize = 0;
			}
		} else if (idxFile.Read(idx->Samples, idx->SampleCount * sizeof(AudioIDXEntry)) != idx->SampleCount * (int)sizeof(AudioIDXEntry)) {
			goto fail;
		}
	}

	qsort(idx->Samples, idx->SampleCount, sizeof(AudioIDXEntry), (int (__cdecl *)(void const *, void const *))stricmp);

	idx->PathFound = 0;

	if (path) {
		WIN32_FIND_DATA find;
		HANDLE handle;

		strcpy(idx->Path, path);
		if (idx->Path[strlen(idx->Path)] == '\\') {
			idx->Path[strlen(idx->Path)] = 0;
		}

		handle = FindFirstFile(idx->Path, &find);

		if (handle != INVALID_HANDLE_VALUE) {
			do {
				if (find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
					idx->PathFound = 1;
					break;
				}
			} while (FindNextFile(handle, &find));
			FindClose(handle);
		}

		if (idx->Path[strlen(idx->Path)] != '\\') {
			strcat(idx->Path, "\\");
		}
	}

	return idx;

fail:
	if (idx) {
		idx->Destroy();
	}
	return 0;
}

// FUNCTION: GAMEMD 0x00401580
void AudioIDXData::Destroy(void)
{
	if (BagFile) {
		delete BagFile;
	}
	if (ExternalFile) {
		delete ExternalFile;
	}
	if (Samples) {
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
		delete[] Samples;
#else
		delete Samples;
#endif
	}
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	delete Loose;
#endif
	delete this;
}

// FUNCTION: GAMEMD 0x004015C0
int __fastcall AudioIDXData::FindSampleIndex(char const * name)
{
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	if (!name) return -1;
	auto *found = SampleCount ? static_cast<AudioIDXEntry *>(bsearch(name, Samples, SampleCount, sizeof(AudioIDXEntry),
		[](void const *key, void const *entry) {
			return _stricmp(static_cast<char const *>(key), static_cast<AudioIDXEntry const *>(entry)->Name);
		})) : nullptr;
	if (!found) {
		if (!Loose) Loose = new LooseAudioTable;
		return Loose->Register(name, SampleCount);
	}
#else
	AudioIDXEntry * found = (AudioIDXEntry *)bsearch(name, Samples, SampleCount, sizeof(AudioIDXEntry), (int (__cdecl *)(void const *, void const *))stricmp);
#endif

	if (found) {
		return (unsigned)((char *)found - (char *)Samples) / sizeof(AudioIDXEntry);
	}
	return -1;
}

// FUNCTION: GAMEMD 0x00401600
char const * __fastcall AudioIDXData::GetSampleName(int index)
{
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	if (index >= SampleCount && GetEntry(index)) return Loose->slots[index - SampleCount]->first.c_str();
#endif
	if (index < 0 || index >= SampleCount) {
		return "Invalid";
	}
	return Samples[index].Name;
}

// FUNCTION: GAMEMD 0x00401620
int __fastcall AudioIDXData::GetSampleSize(int index)
{
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	if (index >= SampleCount) {
		const auto *entry = GetEntry(index);
		return entry ? entry->Size : 0;
	}
#endif
	if (index < 0 || index >= SampleCount) {
		return 0;
	}
	return Samples[index].Size;
}

// FUNCTION: GAMEMD 0x00401640
AudioFormat * __fastcall AudioIDXData::GetSampleInformation(int index, AudioFormat * format)
{
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	auto *entry = GetEntry(index);
	if (!entry) { return nullptr; }
#else
	AudioIDXEntry * entry = &Samples[index];
#endif

	format->Flags = mAUDIO_FORMAT_PCM;
	format->Rate = entry->SampleRate;
	format->Channels = (entry->Flags & 1) ? 2 : 1;
	format->BlockSize = entry->ChunkSize;

	if (entry->Flags & 8) {
		format->Compression = AUDIO_COMPRESS_IMA_ADPCM;
		format->SampleWidth = 2;
	} else {
		format->Compression = AUDIO_COMPRESS_NONE;
		format->SampleWidth = (entry->Flags & 4) ? 2 : 1;
	}
	return format;
}

// FUNCTION: GAMEMD 0x004016B0
void __fastcall AudioIDXData::SetSampleInformation(int index, AudioFormat * format)
{
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	auto *entry = GetEntry(index);
	if (!entry) { return; }
#else
	AudioIDXEntry * entry = &Samples[index];
#endif

	entry->SampleRate = format->Rate;
	entry->Flags = 0;

	if (format->Channels == 2) {
		entry->Flags = 1;
	}
	if (format->SampleWidth == 2) {
		entry->Flags |= 4;
	}
}

// FUNCTION: GAMEMD 0x004016F0
int __fastcall AudioIDXData::OpenSample(int index)
{
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	auto *entry = GetEntry(index);
	if (!entry) { ClearCurrentSample(); return 0; }
#else
	AudioIDXEntry * entry = &Samples[index];
#endif
	int ok = 1;
	AudioFormat format;
	int size;

	ClearCurrentSample();

#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	if (index >= SampleCount) {
		const std::string path = Loose->slots[index - SampleCount]->first + ".wav";
		auto *wave = new CCFileClass(path.c_str());
		AudioFormatInit(&format);
		if (!wave->Is_Available(0) || !wave->Open(FileClass::READ) ||
			!AudioFormatReadWaveFile(wave, &format, &size) || size <= 0) {
			delete wave;
			return 0;
		}
		entry->Size = size;
		entry->SampleRate = format.Rate;
		entry->Flags = (format.Channels == 2 ? 1 : 0) | (format.SampleWidth == 2 ? 4 : 0) |
			(format.Compression == AUDIO_COMPRESS_IMA_ADPCM ? 8 : 0);
		entry->ChunkSize = format.BlockSize;
		CurrentSampleFile = ExternalFile = wave;
		CurrentSampleSize = size;
		return 1;
	}
#endif
	CurrentSampleFile = (RawFileClass *)BagFile;
	CurrentSampleSize = entry->Size;

	if (CurrentSampleFile->Seek(entry->Offset, 0) != entry->Offset) {
		ok = 0;
	}
	if (entry->Size == 0) {
		ok = 0;
	}

	if (PathFound) {
		char file[260];

		strcpy(file, Path);
		strcat(file, entry->Name);
		strcat(file, ".wav");

		RawFileClass * external = new RawFileClass(file);
		ExternalFile = external;

		if (external->Is_Available(0) && external->Open(FileClass::READ)) {
			AudioFormatInit(&format);

			if (AudioFormatReadWaveFile(external, &format, &size)) {
				entry->Flags = 2;
				if (format.SampleWidth == 2) {
					entry->Flags |= 4;
				}
				if (format.Channels == 2) {
					entry->Flags |= 1;
				}
				entry->SampleRate = format.Rate;
				CurrentSampleSize = size;
				CurrentSampleFile = ExternalFile;
				return 1;
			}
		}
		if (ExternalFile) {
			delete ExternalFile;
			ExternalFile = 0;
		}
	}
	return ok;
}

// FUNCTION: GAMEMD 0x004018C0
int __fastcall AudioIDXData::ReadSample(void * buffer, int bytes)
{
	int done;

	if (!CurrentSampleFile) {
		return 0;
	}
	if (bytes > CurrentSampleSize) {
		bytes = CurrentSampleSize;
	}
	done = bytes > 0 ? CurrentSampleFile->Read(buffer, bytes) : 0;
	if (done < 0) {
		done = 0;
	}
	CurrentSampleSize -= done;
	return done;
}

// FUNCTION: GAMEMD 0x00401910
void AudioIDXData::ClearCurrentSample(void)
{
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	CurrentSampleSize = 0;
#endif
	CurrentSampleFile = 0;
	if (ExternalFile) {
		delete ExternalFile;
		ExternalFile = 0;
	}
}

// FUNCTION: GAMEMD 0x00401940
// RawFileClass::File_Name

// SYNTHETIC: GAMEMD 0x00401950
// ??_GCDFileClass@@UAEPAXI@Z

// FUNCTION: GAMEMD 0x00401980
// CCFileClass::Open

// SYNTHETIC: GAMEMD 0x004019A0
// ??_GCCFileClass@@UAEPAXI@Z
