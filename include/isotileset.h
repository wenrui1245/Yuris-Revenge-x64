// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once

#include "rgb.h"

#ifdef YR_MODERN_BUILD
#include <cstddef>
#include <cstdint>
#include <cstring>
#endif

#ifdef YR_MODERN_BUILD
#pragma pack(1)
#else
#pragma pack(4)
#endif
struct IsoTileRecord
{

	int X;
	int Y;

	int ExtraOffset;

	int ZDataOffset;

	int ExtraZOffset;

	int ExtraX;
	int ExtraY;
	int ExtraWidth;
	int ExtraHeight;

	unsigned int IsHasExtraData:1;

	unsigned int IsHasZData:1;

	unsigned int IsRandomized:1;

	unsigned char Height;

	signed char TileType;

	signed char RampType;

	RGBStruct LowColor;
	RGBStruct HighColor;
#ifdef YR_MODERN_BUILD
	unsigned char Padding[3];
#endif
};
#pragma pack()

#ifdef YR_MODERN_BUILD
#pragma pack(1)
#else
#pragma pack(4)
#endif
class IsoTileSet
{
	friend class IsometricTileClass;
	friend class IsometricTileTypeClass;

	public:
#ifdef YR_MODERN_BUILD
		static IsoTileSet const* From_File_Data(void const* data, std::size_t size);
#else
		operator void *() const { return(*this); }
#endif

		IsoTileRecord const * Fetch_Record_Pointer(int index) const
		{
#ifdef YR_MODERN_BUILD
			return Fetch_Record_Pointer_Unsafe(index % Tile_Count());
#else
			return(Tiles[index % Tile_Count()]);
#endif
		}
		IsoTileRecord const * Fetch_Record_Pointer_Unsafe(int index) const
		{
#ifdef YR_MODERN_BUILD
			if (index < 0 || index >= Tile_Count()) {
				return nullptr;
			}
			auto const* bytes = reinterpret_cast<unsigned char const*>(this);
			const auto offset = Record_Offset(bytes, index);
			return offset ? reinterpret_cast<IsoTileRecord const*>(bytes + offset) : nullptr;
#else
			return(Tiles[index]);
#endif
		}

		int Map_Width(void) const { return(MapWidth); }
		int Map_Height(void) const { return(MapHeight); }
		int Tile_Count(void) const { return(MapWidth * MapHeight); }
		int Pixel_Width(void) const { return(Width); }
		int Pixel_Height(void) const { return(Height); }

		int Get_Highest_Height(void) const
		{
			int height = 0;
			for (int index = 0; index < Tile_Count(); ++index) {
				IsoTileRecord const * record = Fetch_Record_Pointer(index);
				if (record != NULL) {
					if (record->Height > height)
						height = record->Height;
				}
			}
			return(height);
		}

	protected:

		int MapWidth;
		int MapHeight;

		int Width;
		int Height;

#ifndef YR_MODERN_BUILD
		IsoTileRecord *Tiles[1];
#endif

	private:
#ifdef YR_MODERN_BUILD
		// The header is followed by one little-endian 32-bit file offset per cell.
		static std::uint32_t Record_Offset(unsigned char const* bytes, int index)
		{
			std::uint32_t offset;
			std::memcpy(&offset, bytes + sizeof(IsoTileSet) + index * sizeof(offset), sizeof(offset));
			return offset;
		}
		IsoTileSet() = default;
#else
		IsoTileSet(void) {};
		IsoTileSet(IsoTileSet const & rvalue);
		IsoTileSet const & operator = (IsoTileSet const & rvalue);
#endif
};
#pragma pack()
