// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "terrain/dx11_tile.h"
#include <span>

namespace YR::Display {

struct TerrainTileDraw {
    TerrainDiamond diamond;
    TerrainRect extra;
    unsigned extraSourceOffset;
    std::span<const unsigned short> palette;
};

struct TerrainTileCheck {
    std::span<const TerrainTileDraw> draws;
    unsigned width;
    unsigned height;
    unsigned baseZ;
    std::span<const unsigned char> indices;
    std::span<const unsigned char> depth;
    std::span<const unsigned char> extraIndices;
    std::span<const unsigned char> extraDepth;
    unsigned extraStride;
    std::span<const unsigned short> lightRemap;
    std::span<const unsigned> alpha;
    std::span<const unsigned> before;
    std::span<const unsigned> expected;
};

void Check_Terrain_Coverage();
void Check_Gpu_Terrain_Tile(const TerrainTileCheck& input, bool hardware);

} // namespace YR::Display
