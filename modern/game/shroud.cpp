// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#define INCLUDE_COM
#include "always.h"
#include "geometry.h"
#include "_rect.h"
#include "abuffer.h"
#include "cell.h"
#include "filesystem.h"
#include "scenario.h"
#include "shroud_blit.h"

void CellClass::Draw_Shroud_Or_Fog_Shape(const Point2D& point, const Rect& clip, int frameIndex)
{
    if (!AlphaBuffer || !Scen) {
        return;
    }

    static const SHPStruct* const shapes[] = {
        static_cast<const SHPStruct*>(FileSystem::LoadFile("SHROUD.SHP", false)),
        static_cast<const SHPStruct*>(FileSystem::LoadFile("FOG.SHP", false)),
    };
    const bool fog = Scen->Special.IsFogOfWar;
    const auto* shape = shapes[fog];
    if (shape) {
        Raster::DrawShroudFrame(*AlphaBuffer, *shape, frameIndex, point, clip, TacticalRect.Y,
            fog ? Raster::ShroudAsset::Fog : Raster::ShroudAsset::Shroud);
    }
}
