// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "game_movie.h"
#include "vqa_plane.h"

namespace YR::Display {

inline unsigned short Vqa_RGB565(const unsigned char* rgb)
{
    return ((rgb[0] & 62) << 10) | ((rgb[1] & 63) << 5) | ((rgb[2] & 63) >> 1);
}

// Called only for explicit software playback or when D3D rejects the frame.
// Convert just the movie into the existing target surface. Do not overwrite
// the decoder's indices or its RGB555 history while recovering.
inline bool Copy_Vqa_Pixels(Surface& target, const Rect& src, const VqaPlane& frame)
{
    if (target.Bytes_Per_Pixel() != 2 || src.X < 0 || src.Y < 0
        || src.X + src.Width > target.Get_Width() || src.Y + src.Height > target.Get_Height()) return false;
    auto* output = static_cast<unsigned char*>(target.Lock(src.Top_Left()));
    if (!output) return false;
    const int pitch = target.Stride();
    // Fallback requires every source pixel once per rejected frame. A second
    // converted cache would add storage plus invalidation on delta/palette changes.
    for (int y = 0; y < src.Height; ++y) {
        const auto* row = frame.pixels + y * frame.pitch;
        auto* dest = reinterpret_cast<unsigned short*>(output + y * pitch);
        if (frame.format == VqaPlane::Format::Indexed) {
            for (int x = 0; x < src.Width; ++x) {
                if (row[x] || !frame.transparent) dest[x] = Vqa_RGB565(frame.palette + 3 * row[x]);
            }
        } else if (frame.format == VqaPlane::Format::RGB555) {
            const auto* words = reinterpret_cast<const unsigned short*>(row);
            for (int x = 0; x < src.Width; ++x) dest[x] = ((words[x] & 0x7fe0) << 1) | (words[x] & 31);
        } else {
            memcpy(dest, row, src.Width * 2);
        }
    }
    return target.Unlock();
}

// A transparent RGB565 blit would also discard opaque black. Only on
// software fallback visit the clipped destination once, testing the original
// index before colour conversion. No extra mask or full-screen copy.
inline bool Copy_Keyed_Vqa(VQHandle& movie, const VqaPlane& frame)
{
    const auto& dest = movie.StretchRect;
    const Rect clip = Intersect(dest, VisibleSurface->Get_Rect());
    if (!clip.Is_Valid()) return true;
    auto* subs = movie.Subtitles;
    auto* canvas = subs && subs->mSubTitles && !subs->Callback && subs->CaptionRect.Is_Valid()
        ? subs->SubSurface : nullptr;
    const auto* text = canvas ? static_cast<const unsigned char*>(canvas->Lock()) : nullptr;
    if (canvas && !text) return false;
    const int textX = canvas ? (HiddenSurface->Get_Width() - canvas->Get_Width()) / 2 - movie.InitialRect.X : 0;
    const int textY = canvas ? HiddenSurface->Get_Height() - canvas->Get_Height() - movie.InitialRect.Y : 0;
    const int textPitch = canvas ? canvas->Stride() : 0;
    const Rect glyphs = canvas ? Intersect(canvas->Get_Rect(), subs->CaptionRect) : Rect(0, 0, 0, 0);
    auto* output = static_cast<unsigned char*>(VisibleSurface->Lock(clip.Top_Left()));
    if (!output) {
        if (canvas) canvas->Unlock();
        return false;
    }
    const int pitch = VisibleSurface->Stride();
    for (int y = 0; y < clip.Height; ++y) {
        const int v = int((clip.Y + y - dest.Y) * 1LL * frame.height / dest.Height);
        const auto* row = frame.pixels + v * frame.pitch;
        auto* pixels = reinterpret_cast<unsigned short*>(output + y * pitch);
        const auto* ink = text && v >= textY + glyphs.Y && v < textY + glyphs.Y + glyphs.Height
            ? reinterpret_cast<const unsigned short*>(text + (v - textY) * textPitch) : nullptr;
        for (int x = 0; x < clip.Width; ++x) {
            const int u = int((clip.X + x - dest.X) * 1LL * frame.width / dest.Width);
            if (ink && u >= textX + glyphs.X && u < textX + glyphs.X + glyphs.Width && ink[u - textX])
                pixels[x] = ink[u - textX];
            else if (row[u]) pixels[x] = Vqa_RGB565(frame.palette + 3 * row[u]);
        }
    }
    if (canvas) canvas->Unlock();
    if (!VisibleSurface->Unlock()) return false;
    Movie_Request_Redraw(VisibleSurface);
    return true;
}

inline bool Copy_Vqa_Fallback(VQHandle& movie, const VqaPlane& frame)
{
    if (frame.transparent) return Copy_Keyed_Vqa(movie, frame);
    const Rect& src = movie.InitialRect;
    if (!Copy_Vqa_Pixels(*HiddenSurface, src, frame)) return false;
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
