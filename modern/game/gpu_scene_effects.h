// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/gpu_sprite_batch.h"
#include "display/dx11_scene_effects.h"

struct PolygonShapeStruct;

namespace YR::Display {

bool Try_Queue_Wave(Surface& dest, const Rect& clip, const Rect& tactical,
    const PolygonShapeStruct& shape, const Point2D& start, int z, unsigned kind,
    WaveParameters params, std::span<const short> phase);

} // namespace YR::Display
