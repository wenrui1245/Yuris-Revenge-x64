// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "iso_extra_blit.h"

#include <algorithm>

#include "always.h"
#include "abuffer.h"
#include "zbuffer.h"

namespace Raster {

void DrawIsoExtraWithDepth(const IsoExtraBlit& blit,
    const ABuffer& alpha, RasterBufferAddress alphaRow,
    const ZBuffer& depth, RasterBufferAddress depthRow)
{
    for (int row = 0; row < blit.height; ++row) {
        const auto* pixels = blit.pixels + row * blit.imageStride;
        const auto* sourceDepth = blit.depthPixels + row * blit.imageStride;
        auto* dest = reinterpret_cast<unsigned short*>(
            reinterpret_cast<unsigned char*>(blit.dest) + row * blit.destStride);

        auto alphaCursor = alphaRow;
        auto depthCursor = depthRow;
        int column = 0;
        while (column < blit.width) {
            // Each ring may wrap at a different pixel. Walk the shared contiguous span first.
            const auto alphaSpan = (alpha.Get_Buffer_End() - alphaCursor) / sizeof(unsigned short);
            const auto depthSpan = (depth.Get_Buffer_End() - depthCursor) / sizeof(unsigned short);
            const auto count = static_cast<int>((std::min)({
                static_cast<RasterBufferAddress>(blit.width - column), alphaSpan, depthSpan}));
            const auto* alphaPixels = reinterpret_cast<const unsigned short*>(alphaCursor);
            auto* destDepth = reinterpret_cast<unsigned short*>(depthCursor);

            for (int pixel = 0; pixel < count; ++pixel) {
                const auto color = pixels[column + pixel];
                const auto z = static_cast<unsigned short>(blit.baseDepth + sourceDepth[column + pixel]);
                if (color && z <= destDepth[pixel]) {
                    dest[column + pixel] = blit.palette[color | blit.lighting[alphaPixels[pixel]]];
                    destDepth[pixel] = z;
                }
            }

            column += count;
            const auto spanBytes = count * sizeof(unsigned short);
            alphaCursor = alpha.Wrap_Overflow(alphaCursor + spanBytes);
            depthCursor = depth.Wrap_Overflow(depthCursor + spanBytes);
        }

        alphaRow = alpha.Wrap_Overflow(alphaRow + alpha.Get_Buffer_Width() * sizeof(unsigned short));
        depthRow = depth.Wrap_Overflow(depthRow + depth.Get_Buffer_Width() * sizeof(unsigned short));
    }
}

} // namespace Raster
