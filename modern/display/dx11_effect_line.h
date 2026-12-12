// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "dx11_sprite_raster.h"
#include <algorithm>

namespace YR::Display {

constexpr bool Is_Depth_Line(SceneRasterMode mode)
{
    return mode == SceneRasterMode::DepthGlowLine || mode == SceneRasterMode::DepthShadedLine;
}

// One row per line stores (dx, |dy|, dz, steps) in firstColumn, pixelCount,
// baseZ and leadSkip. Blocks share the same origin and encode [first,past)
// in shadeOffset, the Y direction in paletteOffset and the initial Z in baseZ.
inline unsigned Line_Level(unsigned step, unsigned delta, unsigned steps)
{
    return (step * delta + (steps - 1u) / 2u) / steps;
}

inline bool Valid_Depth_Line(const SpriteRasterCommand& c, const SpriteRasterRow& row)
{
    const unsigned d = row.leadSkip, first = c.shadeOffset & 65535u, past = c.shadeOffset >> 16;
    if (c.voxelSlot != SpriteRasterCommand::NoVoxel || c.paletteOffset > 1 || unsigned(c.baseZ) > 65535u ||
        row.rleOffset || row.rleSize || d > 65535 || first >= past || past > d ||
        row.firstColumn > d || row.pixelCount > d || row.baseZ < -int(d) || row.baseZ > int(d)) return false;
    if (c.mode == SceneRasterMode::DepthShadedLine && c.tint > 65535) return false;
    const auto extent = [&](unsigned delta) {
        return int(Line_Level(past - 1, delta, d) - Line_Level(first, delta, d) + 1);
    };
    return c.width == extent(row.firstColumn) && c.height == extent(row.pixelCount);
}

} // namespace YR::Display
