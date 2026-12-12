// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "display/dx11_effect_line.h"

namespace YR::Display {

// Only invoked on a software access, cancellation or failed presentation.
// Visit the exact covered steps, including repeated hits on the same pixel.
template<class DepthAt, class AlphaAt>
void Replay_Depth_Line(const SpriteRasterCommand& c, const SpriteRasterRow& slope,
    unsigned short* pixels, int pitch, DepthAt depthAt, AlphaAt alphaAt,
    unsigned short* copy = nullptr, int copyPitch = 0)
{
    const unsigned first = c.shadeOffset & 65535u, past = c.shadeOffset >> 16;
    const auto level = [&](unsigned i, unsigned delta) { return Line_Level(i, delta, slope.leadSkip); };
    const int x0 = level(first, slope.firstColumn), y0 = level(first, slope.pixelCount);
    const bool up = c.paletteOffset != 0;
    for (unsigned i = first; i < past; ++i) {
        const int x = int(level(i, slope.firstColumn)) - x0, y = level(i, slope.pixelCount);
        const int row = up ? c.height - 1 - (y - y0) : y - y0;
        auto& previous = depthAt(x, row);
        const int dz = level(i, std::abs(slope.baseZ));
        const auto z = static_cast<unsigned short>(c.baseZ + (up ? y : -y) + (slope.baseZ < 0 ? -dz : dz));
        if (z >= previous) continue;
        auto& pixel = pixels[row * pitch + x];
        if (c.mode == SceneRasterMode::DepthGlowLine) {
            const auto rgb = DSurface::Deconstruct_Hicolor_Pixel(pixel);
            const auto glow = [&](int channel) { return (std::min)(255, channel + ((int(c.tint) * channel) >> 8)); };
            pixel = static_cast<unsigned short>(DSurface::Build_Hicolor_Pixel(
                glow(rgb.Get_Red()), glow(rgb.Get_Green()), glow(rgb.Get_Blue())));
        } else {
            const int v = alphaAt(x, row);
            if (!v) continue;
            const auto ink = static_cast<unsigned short>(c.tint);
            const auto rgb = DSurface::Deconstruct_Hicolor_Pixel(ink);
            pixel = v == 127 ? ink : static_cast<unsigned short>(DSurface::Build_Hicolor_Pixel(
                rgb.Get_Red() * v >> 7, rgb.Get_Green() * v >> 7, rgb.Get_Blue() * v >> 7));
        }
        if (copy) copy[row * copyPitch + x] = pixel;
        if (c.depthWrite) previous = z;
    }
}

} // namespace YR::Display
