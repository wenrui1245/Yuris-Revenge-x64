// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "dx11_sprite_raster.h"
#include <algorithm>

namespace YR::Display {

constexpr bool Is_Depth_Line(SceneRasterMode mode)
{
    return mode == SceneRasterMode::DepthGlowLine || mode == SceneRasterMode::DepthShadedLine ||
        mode == SceneRasterMode::DepthAntialiasLine || mode == SceneRasterMode::TrailLine ||
        mode == SceneRasterMode::RgbMultiplyingLine || mode == SceneRasterMode::Laser;
}

// One row per line stores (dx, |dy|, dz, steps) in firstColumn, pixelCount,
// baseZ and leadSkip. Blocks share the same origin and encode [first,past)
// in shadeOffset, the Y direction in paletteOffset and the initial Z in baseZ.
inline unsigned Line_Level(unsigned step, unsigned delta, unsigned steps)
{
    return (step * delta + (steps - 1u) / 2u) / steps;
}

// RGB multiplication advances alpha vertically only, from the first
// column of the clipped line even on a later block.
inline unsigned Line_Alpha_Back(const SpriteRasterCommand& c, const SpriteRasterRow& row)
{
    // AA subtracts the horizontal viewport origin only from alpha.
    if (c.mode == SceneRasterMode::DepthAntialiasLine) return row.depthOffset;
    return c.mode == SceneRasterMode::RgbMultiplyingLine
        ? Line_Level(c.shadeOffset & 65535u, row.firstColumn, row.leadSkip) : 0;
}

inline constexpr int MaxLaserRadius = 4096;

inline bool Valid_Depth_Line(const SpriteRasterCommand& c, const SpriteRasterRow& row)
{
    if (c.mode == SceneRasterMode::Laser) {
        // One descriptor per disjoint strip. Relative origin, rim RGB, Q13 tangent,
        // Q4 length and signed depth delta. Keep both dot products in int32.
        return c.voxelSlot == SpriteRasterCommand::NoVoxel && !c.depthWrite &&
            c.shadeOffset >= 1 && c.shadeOffset <= MaxLaserRadius && c.paletteOffset <= 256 && c.voxelY <= 256 &&
            unsigned(c.baseZ) <= 65535 && c.tint <= 0xffffff && row.depthOffset <= 0xffffff &&
            int(row.rleOffset) >= -65535 && int(row.rleOffset) <= 65535 &&
            int(row.rleSize) >= -65535 && int(row.rleSize) <= 65535 &&
            row.baseZ >= -8192 && row.baseZ <= 8192 && row.leadSkip >= -8192 && row.leadSkip <= 8192 &&
            row.firstColumn && row.firstColumn <= 1500000 &&
            int(row.pixelCount) >= -65535 && int(row.pixelCount) <= 65535;
    }
    if (c.mode == SceneRasterMode::DepthAntialiasLine) {
        // AA owns both samples. shadeOffset contains the IEEE intensity,
        // paletteOffset holds direction and the three enabled channels.
        const bool steep = row.firstColumn <= row.pixelCount;
        return c.voxelSlot == SpriteRasterCommand::NoVoxel && c.paletteOffset <= 15 &&
            c.shadeOffset <= 0x3f800000u && unsigned(c.baseZ) <= 65535 && c.tint <= 0xffffff &&
            row.depthOffset <= unsigned(c.x) && !row.rleOffset && !row.rleSize && row.baseZ >= -65535 && row.baseZ <= 65535 &&
            row.firstColumn == unsigned(c.width - 1 - int(steep)) &&
            row.pixelCount == unsigned(c.height - 1 - int(!steep)) &&
            c.width >= 2 && c.height >= 2 && row.leadSkip > 0 &&
            unsigned(row.leadSkip) == (std::max)(row.firstColumn, row.pixelCount);
    }
    const unsigned d = row.leadSkip, first = c.shadeOffset & 65535u, past = c.shadeOffset >> 16;
    if (c.voxelSlot != SpriteRasterCommand::NoVoxel || c.paletteOffset > 1 || unsigned(c.baseZ) > 65535u ||
        row.rleOffset || row.rleSize || d > 65535 || first >= past || past > d ||
        row.firstColumn > d || row.pixelCount > d || row.baseZ < -int(d) || row.baseZ > int(d)) return false;
    if (c.mode == SceneRasterMode::DepthShadedLine && c.tint > 65535) return false;
    if (c.mode == SceneRasterMode::TrailLine &&
        (c.depthWrite || c.tint > 0xffffff || row.depthOffset < 8 || row.depthOffset > 256)) return false;
    if (c.mode == SceneRasterMode::RgbMultiplyingLine &&
        (c.depthWrite || (c.tint & 0x80008000u) || row.depthOffset > 32767 ||
            Line_Alpha_Back(c, row) > unsigned(c.x))) return false;
    const auto extent = [&](unsigned delta) {
        return int(Line_Level(past - 1, delta, d) - Line_Level(first, delta, d) + 1);
    };
    return c.width == extent(row.firstColumn) && c.height == extent(row.pixelCount);
}

} // namespace YR::Display
