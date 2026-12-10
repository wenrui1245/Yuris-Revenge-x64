// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "rect.h"

class ABuffer;
class SHPStruct;

namespace Raster {

void DrawShroudFrame(ABuffer& alpha, const SHPStruct& shape, int frameIndex,
    const Point2D& origin, const Rect& clip, int tacticalTop);

}
