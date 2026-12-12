// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/gpu_sprite_batch.h"
#include "display/dx11_scene_effects.h"

struct PolygonShapeStruct;

namespace YR::Display {

bool Try_Queue_Wave(Surface& dest, const Rect& clip, const Rect& tactical,
    const PolygonShapeStruct& shape, const Point2D& start, int z, unsigned kind,
    WaveParameters params, std::span<const short> phase);

struct RippleExtent {
    int radiusX = 0, radiusY = 0, reach = 0;
    void Include(int x, int y, int height)
    {
        if (x > radiusX) radiusX = x;
        if (y > radiusY) radiusY = y;
        if (2 * height > reach) reach = 2 * height;
    }
};

bool Try_Queue_Ripple(Surface& dest, const Rect& clip, Point2D center, int z,
    const Surface& mask, const RippleExtent& extent);

} // namespace YR::Display
