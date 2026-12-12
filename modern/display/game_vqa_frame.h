// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "game_movie.h"
#include "vqa_plane.h"

namespace YR::Display {

// Called only for explicit software playback or when D3D rejects the frame.
// Convert just the movie into the existing hidden surface. Do not overwrite
// the decoder's indices or its RGB555 history while recovering.
inline bool Copy_Vqa_Fallback(VQHandle& movie, const VqaPlane& frame)
{
    const Rect& src = movie.InitialRect;
    if (!HiddenSurface || HiddenSurface->Bytes_Per_Pixel() != 2 || src.X < 0 || src.Y < 0
        || src.X + src.Width > HiddenSurface->Get_Width() || src.Y + src.Height > HiddenSurface->Get_Height()) return false;
    auto* output = static_cast<unsigned char*>(HiddenSurface->Lock(src.Top_Left()));
    if (!output) return false;
    const int pitch = HiddenSurface->Stride();
    // Fallback requires every source pixel once per rejected frame. A second
    // converted cache would add storage plus invalidation on delta/palette changes.
    for (int y = 0; y < src.Height; ++y) {
        const auto* row = frame.pixels + y * frame.pitch;
        auto* dest = reinterpret_cast<unsigned short*>(output + y * pitch);
        if (frame.format == VqaPlane::Format::Indexed) {
            for (int x = 0; x < src.Width; ++x) {
                const auto* rgb = frame.palette + 3 * row[x];
                dest[x] = ((rgb[0] & 62) << 10) | ((rgb[1] & 63) << 5) | ((rgb[2] & 63) >> 1);
            }
        } else if (frame.format == VqaPlane::Format::RGB555) {
            const auto* words = reinterpret_cast<const unsigned short*>(row);
            for (int x = 0; x < src.Width; ++x) dest[x] = ((words[x] & 0x7fe0) << 1) | (words[x] & 31);
        } else {
            memcpy(dest, row, src.Width * 2);
        }
    }
    if (!HiddenSurface->Unlock()) return false;
    if (auto* subs = movie.Subtitles; subs && subs->mSubTitles && subs->SubSurface && !subs->Callback) {
        const Rect canvas = subs->SubSurface->Get_Rect();
        const Rect dest((HiddenSurface->Get_Width() - canvas.Width) / 2,
            HiddenSurface->Get_Height() - canvas.Height, canvas.Width, canvas.Height);
        HiddenSurface->Blit_From(dest, *subs->SubSurface, canvas, true, true);
    }
    Movie_Blit_Frame(*HiddenSurface, src, movie.StretchRect);
    return true;
}

} // namespace YR::Display
