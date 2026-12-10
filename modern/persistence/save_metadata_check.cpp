// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "savever.h"
#include "saveformat.h"
#include <comdef.h>
#include <cstdio>
#include <cstdlib>
#include <string>

void Require(bool result, const char* message)
{
	if (!result) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

IStoragePtr MakeStorage(const SaveVersionInfo &source)
{
	ILockBytesPtr bytes;
	Require(CreateILockBytesOnHGlobal(nullptr, TRUE, &bytes) == S_OK, "numeric memory backing");
	IStoragePtr storage;
	Require(StgCreateDocfileOnILockBytes(bytes, STGM_CREATE | STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, &storage) == S_OK, "numeric storage");
	auto metadata = source;
	Require(metadata.Save(storage) == S_OK, "numeric fixture");
	return storage;
}

void CheckFields()
{
	SaveVersionInfo source;
	source.Set_Version(SaveFormat::Version);
	source.Set_Internal_Version(SaveFormat::Layout);
	std::string executable(259, 'x');
	source.Set_Executable_Name(executable.c_str());
	for (int id : {PIDSI_G_VERSION, PIDSI_INTERNAL_VER, PIDSI_SCENARIO_NUM, PIDSI_CAMPAIGN_NUM,
		PIDSI_GAME_TYPE, PIDSI_G_START_TIME, PIDSI_LAST_SAVE_TIME, PIDSI_G_PLAY_TIME}) {
		auto storage = MakeStorage(source);
		SaveVersionInfo loaded;
		Require(loaded.Load(storage) == S_OK && loaded.Get_Executable_Name() == executable, "long executable property roundtrip");
		IPropertySetStoragePtr sets(storage);
		IPropertyStoragePtr properties;
		Require(sets->Open(FMTID_SummaryInformation, STGM_READWRITE | STGM_SHARE_EXCLUSIVE, &properties) == S_OK, "numeric property open");
		PROPSPEC spec{}; spec.ulKind = PRSPEC_PROPID; spec.propid = id;
		PROPVARIANT wrong{}; wrong.vt = VT_LPWSTR; wrong.pwszVal = const_cast<wchar_t*>(L"wrong type");
		Require(properties->WriteMultiple(1, &spec, &wrong, PID_FIRST_USABLE) == S_OK, "wrong numeric type");
		properties.Release();
		Require(FAILED(loaded.Load(storage)), "reject wrong numeric property type");
		Require(sets->Open(FMTID_SummaryInformation, STGM_READWRITE | STGM_SHARE_EXCLUSIVE, &properties) == S_OK, "reopen numeric property");
		Require(properties->DeleteMultiple(1, &spec) == S_OK, "remove required numeric property");
		properties.Release();
		Require(FAILED(loaded.Load(storage)), "reject absent numeric property");
		Require(sets->Delete(FMTID_SummaryInformation) == S_OK, "numeric fallback");
		Require(loaded.Load(storage) == S_OK && loaded.Get_Executable_Name() == executable, "long executable fallback roundtrip");
		const ULONG width = id == PIDSI_G_START_TIME || id == PIDSI_LAST_SAVE_TIME || id == PIDSI_G_PLAY_TIME ? sizeof(FILETIME) : sizeof(int);
		for (ULONG size = width; size-- > 0;) {
			IStreamPtr stream;
			Require(storage->OpenStream(Stream_Name_From_ID(id), nullptr, STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, &stream) == S_OK, "numeric fallback open");
			ULARGE_INTEGER cut{}; cut.QuadPart = size;
			Require(stream->SetSize(cut) == S_OK, "truncate numeric field");
			stream.Release();
			Require(FAILED(loaded.Load(storage)), "reject every truncated numeric prefix");
		}
	}
}

int main()
{
	Require(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)), "initialize COM");
	CheckFields();
	{
		ILockBytesPtr bytes;
		Require(CreateILockBytesOnHGlobal(nullptr, TRUE, &bytes) == S_OK, "memory backing");
		IStoragePtr storage;
		Require(StgCreateDocfileOnILockBytes(bytes, STGM_CREATE | STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, &storage) == S_OK, "create storage");
		SaveVersionInfo original;
		original.Set_Version(SaveFormat::Version);
		original.Set_Internal_Version(SaveFormat::Layout);
		original.Set_Scenario_Description(L"x64 roundtrip");
		original.Set_Player_House(L"House");
		original.Set_Player_Name("Player");
		original.Set_Executable_Name("engine-x64.exe");
		Require(original.Save(storage) == S_OK, "write metadata");
		SaveVersionInfo loaded;
		Require(loaded.Load(storage) == S_OK, "read metadata");
		Require(SaveFormat::Accepts(loaded.Get_Version(), loaded.Get_Internal_Version()), "preserve x64 format");
		Require(wcscmp(loaded.Get_Scenario_Description(), L"x64 roundtrip") == 0 && strcmp(loaded.Get_Player_Name(), "Player") == 0, "metadata values");
		IPropertySetStoragePtr sets(storage);
		IPropertyStoragePtr properties;
		Require(sets->Open(FMTID_SummaryInformation, STGM_READWRITE | STGM_SHARE_EXCLUSIVE, &properties) == S_OK, "open properties");
		PROPSPEC spec = {};
		spec.ulKind = PRSPEC_PROPID;
		spec.propid = PIDSI_PLAYER_HOUSE;
		std::wstring oversized(200, L'x');
		PROPVARIANT value = {};
		value.vt = VT_LPWSTR;
		value.pwszVal = oversized.data();
		Require(properties->WriteMultiple(1, &spec, &value, PID_FIRST_USABLE) == S_OK, "write oversized field");
		properties.Release();
		Require(FAILED(loaded.Load(storage)), "reject oversized house without overflowing its field");
		Require(sets->Delete(FMTID_SummaryInformation) == S_OK, "test stream fallback");
		Require(loaded.Load(storage) == S_OK, "fallback stream roundtrip");
		IStreamPtr stream;
		Require(storage->OpenStream(Stream_Name_From_ID(PIDSI_PLAYER_HOUSE), nullptr, STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, &stream) == S_OK, "open fallback field");
		ULARGE_INTEGER truncated = {};
		truncated.QuadPart = 1;
		Require(stream->SetSize(truncated) == S_OK, "truncate wide character");
		stream.Release();
		Require(FAILED(loaded.Load(storage)), "reject truncated fallback string");
	}
	CoUninitialize();
	std::puts("x64 metadata roundtrip, field bounds and truncated input passed");
}
