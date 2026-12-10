// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "raster_buffer_address.h"

class ABuffer;
class ZBuffer;

namespace Raster {

struct IsoExtraBlit {
    const unsigned char* pixels;
    const unsigned char* depthPixels;
    unsigned short* dest;
    const unsigned short* palette;
    const unsigned short* lighting;
    int width;
    int height;
    unsigned int imageStride;
    unsigned int destStride;
    unsigned int baseDepth;
};

void DrawIsoExtraWithDepth(const IsoExtraBlit& blit,
    const ABuffer& alpha, RasterBufferAddress alphaRow,
    const ZBuffer& depth, RasterBufferAddress depthRow);

} // namespace Raster
