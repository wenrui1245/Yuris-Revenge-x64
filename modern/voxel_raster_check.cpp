// SPDX-License-Identifier: GPL-3.0-or-later
#include "voxel_raster.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdint>

#include "always.h"
#include "voxlib.h"

extern "C" {
short VoxelPixelDeltaTable[VOXEL_BITMAP_WIDTH][2];
unsigned char VoxelNormalTranslateTable[VOXEL_PALETTE_SIZE];
unsigned char VoxelPaletteTranslateTable[MAX_PALETTE_LOOKUP_ENTRIES][VOXEL_PALETTE_SIZE];
unsigned char VoxelDrawBuffer[VOXEL_BITMAP_WIDTH * VOXEL_BITMAP_HEIGHT];
}

namespace {

using Buffer = std::array<unsigned char, VOXEL_BITMAP_WIDTH * VOXEL_BITMAP_HEIGHT>;
constexpr unsigned char clearColor = 0x74;

bool Matches(const Buffer& expected, const char* test)
{
    if (std::equal(expected.begin(), expected.end(), VoxelDrawBuffer)) {
        return true;
    }
    std::fprintf(stderr, "Voxel raster failed: %s\n", test);
    return false;
}

bool CheckSpan(VoxelRasterEntry& draw, bool reverse, bool lit, bool colorOnly = false)
{
    constexpr int firstPixel = 26 * VOXEL_BITMAP_WIDTH;
    constexpr int secondPixel = 27 * VOXEL_BITMAP_WIDTH + 1;
    std::int32_t start = 0;
    unsigned char normalData[]{1, 2, 9, 3, 10, 5, 2, 1, 0, 0};
    unsigned char colorData[]{1, 2, 9, 10, 2, 1, 0, 0};
    std::int32_t end = colorOnly ? sizeof(colorData) - 1 : sizeof(normalData) - 1;
    VoxelFuncArgumentStruct state{
        reinterpret_cast<unsigned char*>(&start), reinterpret_cast<unsigned char*>(&end), colorOnly ? colorData : normalData,
        0, 1, 1,
        {{0xFE80, 0x18FF, 0x1234}, {0, 0, 0}, {0, 0, 0}, {0x0180, 0x0100, 0}},
        1, 1, 4,
    };

    VoxelNormalTranslateTable[3] = 2;
    VoxelNormalTranslateTable[5] = 4;
    VoxelPaletteTranslateTable[2][9] = 51;
    VoxelPaletteTranslateTable[4][10] = 52;
    const auto colorA = lit ? 51 : 9;
    const auto colorB = lit ? 52 : 10;

    Buffer expected;
    expected.fill(clearColor);
    std::fill_n(VoxelDrawBuffer, expected.size(), clearColor);
    expected[firstPixel] = reverse ? colorB : colorA;
    expected[secondPixel] = reverse ? colorA : colorB;
    draw(&state);
    return Matches(expected, "packed coordinate carry, traversal and lighting")
        && state.StartIndex == 1 && state.TransformMatrix[0].K == 0x1234;
}

bool CheckColumns()
{
    std::int32_t starts[]{-1, 0, 4, 8};
    std::int32_t ends[]{-1, 3, 7, 11};
    unsigned char data[]{0, 1, 20, 1, 0, 1, 21, 1, 0, 1, 22, 1};
    VoxelFuncArgumentStruct state{
        reinterpret_cast<unsigned char*>(starts), reinterpret_cast<unsigned char*>(ends), data,
        3, -1, -2,
        {{0x0500, 0x0500, 0}, {0x0100, 0, 0}, {0, 0x0100, 0}, {0, 0, 0}},
        2, 2, 1,
    };
    Buffer expected;
    expected.fill(clearColor);
    std::fill_n(VoxelDrawBuffer, expected.size(), clearColor);
    expected[5 * VOXEL_BITMAP_WIDTH + 5] = 22;
    expected[5 * VOXEL_BITMAP_WIDTH + 6] = 21;
    expected[6 * VOXEL_BITMAP_WIDTH + 5] = 20;
    Draw_Voxel_Regular_ASM(&state);
    return Matches(expected, "signed strides and empty columns")
        && state.StartIndex == -1 && state.TransformMatrix[0].I == 0x0600
        && state.TransformMatrix[0].J == 0x0600;
}

bool CheckBounds()
{
    std::int32_t first = 0;
    std::int32_t last = 3;
    unsigned char data[]{0, 1, 9, 3, 1};
    VoxelFuncArgumentStruct state{
        reinterpret_cast<unsigned char*>(&first), reinterpret_cast<unsigned char*>(&last), data,
        0, 1, 1, {{0xFF00, 0xFF00, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}}, 1, 1, 1,
    };
    Buffer expected;
    expected.fill(clearColor);
    std::fill_n(VoxelDrawBuffer, expected.size(), clearColor);
    auto truncated = state;
    Draw_Voxel_Regular_Normals_ASM(&truncated);
    if (!Matches(expected, "truncated span")) {
        return false;
    }

    // A full-strength normal may round above the last shade.
    last = 4;
    VoxelNormalTranslateTable[3] = MAX_PALETTE_LOOKUP_ENTRIES;
    VoxelPaletteTranslateTable[MAX_PALETTE_LOOKUP_ENTRIES - 1][9] = 63;
    expected.back() = 63;
    Draw_Voxel_Regular_Lighting_Normals_ASM(&state);
    return Matches(expected, "palette bound and one write to the final pixel");
}

} // namespace

int main()
{
    const bool success = CheckSpan(Draw_Voxel_Regular_Normals_ASM, false, false)
        && CheckSpan(Draw_Voxel_Reverse_Normals_ASM, true, false)
        && CheckSpan(Draw_Voxel_Regular_Lighting_Normals_ASM, false, true)
        && CheckSpan(Draw_Voxel_Reverse_Lighting_Normals_ASM, true, true)
        && CheckSpan(Draw_Voxel_Regular_ASM, false, false, true)
        && CheckSpan(Draw_Voxel_Reverse_ASM, true, false, true)
        && CheckColumns() && CheckBounds();
    return success ? 0 : 1;
}
