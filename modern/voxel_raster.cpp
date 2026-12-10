// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Derived from the voxel drawers in src/ra2asm/winasm.asm.
// EA's GPL Section 7 terms apply (COPYING.md).

#include "voxel_raster.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "always.h"
#include "voxlib.h"

namespace {

enum class SpanFormat { Color, Normal, LitNormal };

std::uint32_t PackXY(unsigned short x, unsigned short y)
{
    return (static_cast<std::uint32_t>(y) << 16) | x;
}

std::int32_t ReadSpanOffset(const unsigned char* table, int column)
{
    std::int32_t offset;
    const auto byteOffset = static_cast<std::ptrdiff_t>(column) * static_cast<std::ptrdiff_t>(sizeof(offset));
    std::memcpy(&offset, table + byteOffset, sizeof(offset));
    return offset;
}

template<bool Reverse, SpanFormat Format>
void DrawSpan(const VoxelFuncArgumentStruct& state, std::uint32_t position,
    std::uint32_t step, std::int32_t first, std::int32_t last)
{
    const auto* data = state.DataOffset;
    std::ptrdiff_t cursor = Reverse ? last : first;
    auto bytesLeft = static_cast<std::ptrdiff_t>(last) - first + 1;
    int depthLeft = state.ZSize;
    constexpr int voxelBytes = Format == SpanFormat::Color ? 1 : 2;
    while (depthLeft > 0 && bytesLeft >= 3) {
        // A run stores the skipped depth, a count, its voxels, and the count again.
        const int count = data[cursor + (Reverse ? 0 : 1)];
        const int runBytes = voxelBytes * count + 3;
        if (runBytes > bytesLeft) {
            break;
        }
        const int skip = data[cursor - (Reverse ? runBytes - 1 : 0)];
        if (skip + count > depthLeft) {
            break;
        }

        // A skip as long as the span draws nothing and has no initialized delta entry.
        const auto skipStep = skip < state.ZSize
            ? PackXY(VoxelPixelDeltaTable[skip][0], VoxelPixelDeltaTable[skip][1]) : 0;
        // The original adds packed 8.8 coordinates, so a carry from X advances Y.
        if constexpr (!Reverse) {
            position += skipStep;
        }

        auto colorOffset = cursor + (Reverse ? -voxelBytes : 2);
        for (int i = 0; i < count; ++i) {
            auto color = data[colorOffset];
            if constexpr (Format == SpanFormat::LitNormal) {
                const auto normal = data[colorOffset + 1];
                const auto shade = std::min<int>(VoxelNormalTranslateTable[normal], MAX_PALETTE_LOOKUP_ENTRIES - 1);
                color = VoxelPaletteTranslateTable[shade][color];
            }

            const auto pixel = ((position >> 16) & 0xFF00u) | ((position >> 8) & 0xFFu);
            VoxelDrawBuffer[pixel] = color;
            position += step;
            colorOffset += Reverse ? -voxelBytes : voxelBytes;
        }

        if constexpr (Reverse) {
            position += skipStep;
        }
        depthLeft -= skip + count;
        cursor += Reverse ? -runBytes : runBytes;
        bytesLeft -= runBytes;
    }
}

template<bool Reverse, SpanFormat Format>
void DrawVoxel(VoxelFuncArgumentStruct& state)
{
    if (!state.XSize || !state.YSize || !state.ZSize) {
        return;
    }

    auto& origin = state.TransformMatrix[0];
    const auto& column = state.TransformMatrix[1];
    const auto& row = state.TransformMatrix[2];
    const auto& depth = state.TransformMatrix[3];
    const auto stepX = PackXY(column.I, column.J);
    const auto stepY = PackXY(row.I, row.J);
    const auto stepZ = PackXY(depth.I, depth.J);
    unsigned short dx = 0;
    unsigned short dy = 0;
    int deltaCount = state.ZSize;
    if constexpr (Format == SpanFormat::Color) {
        // The one-byte variant used a different table extent in x86.
        deltaCount = state.ZSize == 255 ? VOXEL_BITMAP_WIDTH : 255 - state.ZSize;
    }
    for (int z = 0; z < deltaCount; ++z) {
        VoxelPixelDeltaTable[z][0] = static_cast<short>(dx);
        VoxelPixelDeltaTable[z][1] = static_cast<short>(dy);
        dx += depth.I;
        dy += depth.J;
    }

    auto rowPosition = PackXY(origin.I, origin.J);
    auto rowIndex = state.StartIndex;
    auto lastPosition = rowPosition;
    for (int y = 0; y < state.YSize; ++y) {
        auto columnPosition = rowPosition;
        auto index = rowIndex;
        for (int x = 0; x < state.XSize; ++x) {
            const auto first = ReadSpanOffset(state.StartOffset, index);
            if (first >= 0) {
                const auto last = ReadSpanOffset(state.EndOffset, index);
                if (last >= first) {
                    DrawSpan<Reverse, Format>(state, columnPosition, stepZ, first, last);
                }
            }
            columnPosition += stepX;
            index += state.StrideX;
        }
        lastPosition = columnPosition - stepX;
        rowPosition += stepY;
        rowIndex += state.StrideY;
    }

    origin.I = static_cast<unsigned short>(lastPosition);
    origin.J = static_cast<unsigned short>(lastPosition >> 16);
    state.StartIndex = rowIndex;
}

} // namespace

void __cdecl Draw_Voxel_Regular_Normals_ASM(VoxelFuncArgumentStruct* state)
{
    DrawVoxel<false, SpanFormat::Normal>(*state);
}

void __cdecl Draw_Voxel_Reverse_Normals_ASM(VoxelFuncArgumentStruct* state)
{
    DrawVoxel<true, SpanFormat::Normal>(*state);
}

void __cdecl Draw_Voxel_Regular_Lighting_Normals_ASM(VoxelFuncArgumentStruct* state)
{
    DrawVoxel<false, SpanFormat::LitNormal>(*state);
}

void __cdecl Draw_Voxel_Reverse_Lighting_Normals_ASM(VoxelFuncArgumentStruct* state)
{
    DrawVoxel<true, SpanFormat::LitNormal>(*state);
}

void __cdecl Draw_Voxel_Regular_ASM(VoxelFuncArgumentStruct* state)
{
    DrawVoxel<false, SpanFormat::Color>(*state);
}

void __cdecl Draw_Voxel_Reverse_ASM(VoxelFuncArgumentStruct* state)
{
    DrawVoxel<true, SpanFormat::Color>(*state);
}
