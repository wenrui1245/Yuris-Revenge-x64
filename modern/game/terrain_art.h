// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "_convert.h"
#include "cell.h"
#include "globals.h"
#include "lightcon.h"
#include "terrtype.h"
#include "vector.h"
#if defined(YR_X64_DX11)
#include "draw.h"
#include "gpu_sprite_batch.h"
#include <climits>
#endif

namespace YR::Display {

inline constexpr int OreDrillLift = 16;

// Preserve an unowned tile as such. The sprite provider chooses the viewer's
// color scheme only when a palette actually requests a remap.
inline HouseClass* Terrain_Owner(const CellClass& cell)
{
    return unsigned(cell.Owner) < unsigned(Houses.Count()) ? Houses[cell.Owner] : nullptr;
}

struct TerrainArt {
    ConvertClass* drawer;
    int brightness;
    int lift;
};

// The ore drill is a TerrainType, but its SHP uses the object palette.
inline TerrainArt Terrain_Art(const TerrainTypeClass& type, const CellClass& cell)
{
    if (type.IsTiberiumSpawn)
        return {TiberiumDrawer ? TiberiumDrawer : cell.Drawer, cell.Brightness, OreDrillLift};
    return {cell.Drawer, cell.TileBrightness, 0};
}

#if defined(YR_X64_DX11)
// Plain SHAPE_ALPHA ignores depth but forces pending terrain back onto the CPU.
// Use a read-only lit draw. The first row adds at most a 16-bit scroll delta
// and ZGRAD_GROUND decreases it, so even depth zero passes on GPU and replay.
inline bool Draw_Captured_Smudge(Surface& surface, ConvertClass& drawer, const ShapeSet* image,
    int frame, const Point2D& point, const Rect& clip, int brightness, int fade = 0)
{
    if (!Is_Sprite_Capture_Active(&surface)) return false;
    constexpr int alwaysPass = -1 - USHRT_MAX;
    Draw_Shape(surface, drawer, image, frame, point, clip,
        ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZREAD | fade),
        nullptr, alwaysPass, ZGRAD_GROUND, brightness);
    return true;
}
#endif

} // namespace YR::Display
