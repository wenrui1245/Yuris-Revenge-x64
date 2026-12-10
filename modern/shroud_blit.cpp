// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Based on CellClass::Draw_Shroud_Or_Fog_Shape in src/ra2asm/cell.asm.

#include <algorithm>
#include <cstddef>

#include "always.h"
#include "abuffer.h"
#include "msanim.h"
#include "shroud_blit.h"

namespace {

void WriteAlphaSpan(unsigned short* dest, const unsigned char* source, std::size_t count)
{
    for (std::size_t i = 0; i < count; ++i) {
        if (source[i] != 0xFE) {
            dest[i] = source[i];
        }
    }
}

}

void Raster::DrawShroudFrame(ABuffer& alpha, const SHPStruct& shape, int frameIndex,
    const Point2D& origin, const Rect& clip, int tacticalTop)
{
    const auto& bounds = alpha.Get_Bounds();
    const Rect alphaClip = Intersect(clip, Rect(0, tacticalTop, bounds.Width, bounds.Height));
    // The original also rejects a cell origin beyond the right or bottom of the clip.
    if (!alphaClip.Is_Valid() || origin.X >= alphaClip.X + alphaClip.Width
        || origin.Y >= alphaClip.Y + alphaClip.Height) {
        return;
    }

    const Rect frame = shape.GetFrameBounds(frameIndex) + origin;
    const Rect visible = Intersect(alphaClip, frame);
    if (!visible.Is_Valid()) {
        return;
    }

    const auto* pixels = shape.GetPixels(frameIndex);
    if (!pixels) {
        return;
    }

    const auto sourceX = visible.X - frame.X;
    const auto sourceY = visible.Y - frame.Y;
    const auto sourceStride = static_cast<std::size_t>(frame.Width);
    const auto width = static_cast<std::size_t>(visible.Width);
    const auto alphaStride = static_cast<RasterBufferAddress>(alpha.Get_Buffer_Width()) * sizeof(unsigned short);
    const auto alphaEnd = alpha.Get_Buffer_End();
    auto alphaRow = alpha.Get_Buffer_Offset(Point2D(visible.X, visible.Y - tacticalTop));
    for (int y = 0; y < visible.Height; ++y) {
        const auto* source = pixels + (sourceY + y) * sourceStride + sourceX;
        const auto contiguous = std::min(width, (alphaEnd - alphaRow) / sizeof(unsigned short));
        WriteAlphaSpan(reinterpret_cast<unsigned short*>(alphaRow), source, contiguous);
        if (contiguous < width) {
            // The remainder of this scanline starts at the beginning of the ring.
            WriteAlphaSpan(reinterpret_cast<unsigned short*>(alpha.Wrap_Overflow(alphaEnd)),
                source + contiguous, width - contiguous);
        }
        alphaRow = alpha.Wrap_Overflow(alphaRow + alphaStride);
    }
}
