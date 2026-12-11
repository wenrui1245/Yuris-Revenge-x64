// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "terrain/dx11_tile.h"
#include <span>

namespace YR::Display {

struct TerrainDiamondDraw {
    TerrainDiamond diamond;
    std::span<const unsigned short> palette;
};

struct TerrainDiamondCheck {
    std::span<const TerrainDiamondDraw> draws;
    unsigned width;
    unsigned height;
    unsigned baseZ;
    std::span<const unsigned char> indices;
    std::span<const unsigned char> depth;
    std::span<const unsigned short> lightRemap;
    std::span<const unsigned> alpha;
    std::span<const unsigned> before;
    std::span<const unsigned> expected;
};

void Check_Terrain_Coverage();
void Check_Gpu_Terrain_Diamond(const TerrainDiamondCheck& input, bool hardware);

} // namespace YR::Display
