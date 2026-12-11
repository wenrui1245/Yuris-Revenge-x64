// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "ccfile.h"
#include "msanim.h"
#include "lcw_codec.h"

#include <cstring>
#include <limits>
#include <memory>
#include <new>

SHPStruct * Load_Endgame_Shape(CCFileClass &file)
{
	constexpr size_t frame_count = 4;
	constexpr size_t native_header_size = sizeof(SHPStruct) + frame_count * sizeof(SHPFrame);
	constexpr size_t legacy_header_size = 14;
	constexpr size_t legacy_index_size = 8;
	constexpr size_t legacy_index_end = legacy_header_size + (frame_count + 1) * legacy_index_size;
	if (!file.Open(FileClass::READ)) return nullptr;
	const int size = file.Size();
	if (size < static_cast<int>(legacy_index_end)) return nullptr;
	auto data = std::make_unique<unsigned char[]>(size);
	if (file.Read(data.get(), size) != size) return nullptr;

	auto read_short = [&](size_t offset) {
		return static_cast<unsigned>(data[offset]) | (static_cast<unsigned>(data[offset + 1]) << 8);
	};
	// The native SHP uses a zero version word. The older four-frame banner
	// uses a frame count there, followed by a 24-bit index into LCW data.
	if (read_short(0) == 0 && size >= static_cast<int>(native_header_size)
		&& read_short(2) != 0 && read_short(4) != 0 && read_short(6) >= frame_count) {
		const size_t header_size = sizeof(SHPStruct) + read_short(6) * sizeof(SHPFrame);
		if (header_size > static_cast<size_t>(size)) return nullptr;
		for (size_t index = 0; index < frame_count; ++index) {
			SHPFrame frame{};
			memcpy(&frame, data.get() + sizeof(SHPStruct) + index * sizeof(SHPFrame), sizeof(frame));
			if (frame.Offset == 0) continue;
			if (frame.Width <= 0 || frame.Height <= 0 || frame.Offset < static_cast<int>(header_size)
				|| frame.Offset >= size || (!(frame.Flags & 2) && frame.Width * frame.Height > size - frame.Offset)) {
				return nullptr;
			}
		}
		auto *shape = static_cast<unsigned char *>(::operator new(size));
		memcpy(shape, data.get(), size);
		return reinterpret_cast<SHPStruct *>(shape);
	}

	const unsigned width = read_short(6);
	const unsigned height = read_short(8);
	constexpr auto max_dimension = (std::numeric_limits<short>::max)();
	if (read_short(0) != frame_count || width == 0 || width > max_dimension
		|| height == 0 || height > max_dimension) return nullptr;

	const size_t pixel_count = static_cast<size_t>(width) * height;
	const size_t total_size = native_header_size + frame_count * pixel_count;
	if (total_size > (std::numeric_limits<int>::max)()) return nullptr;
	unsigned offsets[frame_count + 1];
	for (size_t index = 0; index <= frame_count; ++index) {
		const size_t entry = legacy_header_size + index * legacy_index_size;
		offsets[index] = read_short(entry) | (static_cast<unsigned>(data[entry + 2]) << 16);
		if (offsets[index] < legacy_index_end || offsets[index] > static_cast<unsigned>(size)
			|| (index != 0 && offsets[index] <= offsets[index - 1])
			|| (index < frame_count && data[entry + 3] != 0x80)) return nullptr;
	}

	// Decode the independent LCW frames once and use the regular SHP blitter.
	auto *buffer = static_cast<unsigned char *>(::operator new(total_size));
	auto shape = std::unique_ptr<SHPStruct>(new (buffer) SHPStruct{
		0, static_cast<short>(width), static_cast<short>(height), static_cast<short>(frame_count)});
	for (size_t index = 0; index < frame_count; ++index) {
		const size_t pixel_offset = native_header_size + index * pixel_count;
		if (LCW::Decode({data.get() + offsets[index], offsets[index + 1] - offsets[index]},
			{buffer + pixel_offset, pixel_count}) != static_cast<int>(pixel_count)) return nullptr;
		SHPFrame frame{};
		frame.Width = shape->Width;
		frame.Height = shape->Height;
		frame.Flags = 1;
		frame.Offset = static_cast<int>(pixel_offset);
		memcpy(buffer + sizeof(SHPStruct) + index * sizeof(frame), &frame, sizeof(frame));
	}
	return shape.release();
}
