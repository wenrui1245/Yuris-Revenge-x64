// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "display/dx11_effect_line.h"
#include "dsurface.h"
#include <bit>

int __fastcall Brighten_Hicolor_Pixel(RGBClass const* rgb, int red, int green, int blue);

namespace YR::Display {

inline unsigned short Antialias_Color(unsigned short before, const SpriteRasterCommand& c, int cov, int weight)
{
    const int index = int(double(weight) * std::bit_cast<float>(c.shadeOffset));
    const auto gradient = [](int i) {
        const int t = i - 128;
        return 128 + ((t * t * t) >> 14);
    };
    const int ink = gradient(index), back = gradient(256 - index);
    const auto rgb = DSurface::Deconstruct_Hicolor_Pixel(before);
    const auto blend = [&](int old, unsigned bit, unsigned shift) {
        if (!(c.paletteOffset & bit)) return old;
        const int channel = (c.tint >> shift) & 255u;
        const int value = int(unsigned(cov) * (channel * ink + old * back)) >> 15;
        return (std::min)(255, value);
    };
    return static_cast<unsigned short>(DSurface::Build_Hicolor_Pixel(
        blend(rgb.Get_Red(), 8, 16), blend(rgb.Get_Green(), 4, 8), blend(rgb.Get_Blue(), 2, 0)));
}

template<class DepthAt, class AlphaAt>
void Replay_Antialias_Line(const SpriteRasterCommand& c, const SpriteRasterRow& s,
    unsigned short* pixels, int pitch, DepthAt depthAt, AlphaAt alphaAt, unsigned short* copy, int copyPitch)
{
    const int d = s.leadSkip, dz = std::abs(s.baseZ);
    const bool steep = s.firstColumn <= s.pixelCount, up = c.paletteOffset & 1;
    const bool doubled = !steep && dz > d;
    const int grad = 256 * (std::min)(s.firstColumn, s.pixelCount) / d;
    const int count = doubled ? (d + 1) / 2 : d;
    for (int i = 0; i < count; ++i) {
        const int t = i * grad, minor = t ? (t - 1) >> 8 : 0;
        const int x = steep ? minor : i, y = steep ? i : minor;
        const int row = up ? c.height - 1 - y : y;
        const int cov = alphaAt(x, row);
        if (!cov) continue;
        auto& previous = depthAt(x, row);
        const int delta = Line_Level(i, (std::min)(d, dz), d);
        const auto z = static_cast<unsigned short>(c.baseZ + (up ? y : -y) + (s.baseZ < 0 ? -delta : delta));
        if (z >= previous) continue;
        const int px = doubled ? 2 * i : x, nx = px + int(steep), ny = row + (steep ? 0 : up ? -1 : 1);
        auto& a = pixels[row * pitch + px];
        auto& b = pixels[ny * pitch + nx];
        const int w = t - (minor << 8);
        const auto primary = Antialias_Color(steep ? a : b, c, cov, 256 - w);
        b = Antialias_Color(steep ? b : a, c, cov, w);
        a = primary;
        if (copy) {
            copy[row * copyPitch + px] = a;
            copy[ny * copyPitch + nx] = b;
        }
        if (c.depthWrite) previous = z;
    }
}

// Only invoked on a software access, cancellation or failed presentation.
// Visit the exact covered steps, including repeated hits on the same pixel.
template<class DepthAt, class AlphaAt>
void Replay_Depth_Line(const SpriteRasterCommand& c, const SpriteRasterRow& slope,
    unsigned short* pixels, int pitch, DepthAt depthAt, AlphaAt alphaAt,
    unsigned short* copy = nullptr, int copyPitch = 0)
{
    if (c.mode == SceneRasterMode::DepthAntialiasLine) {
        Replay_Antialias_Line(c, slope, pixels, pitch, depthAt, alphaAt, copy, copyPitch);
        return;
    }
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
        } else if (c.mode == SceneRasterMode::RgbMultiplyingLine) {
            const int v = alphaAt(0, row);
            const auto rgb = DSurface::Deconstruct_Hicolor_Pixel(pixel);
            pixel = static_cast<unsigned short>(Brighten_Hicolor_Pixel(&rgb,
                (int(c.tint >> 16) * v) >> 7, (int(c.tint & 65535u) * v) >> 7,
                (int(slope.depthOffset) * v) >> 7));
        } else if (c.mode == SceneRasterMode::TrailLine) {
            const int v = alphaAt(x, row);
            if (!v) continue;
            const auto rgb = DSurface::Deconstruct_Hicolor_Pixel(pixel);
            const int fade = slope.depthOffset;
            const auto blend = [&](int old, int shift) {
                const int ink = (c.tint >> shift) & 255u;
                return (((old * (256 - fade)) >> 8) + ((ink * fade) >> 8)) * v >> 7;
            };
            pixel = static_cast<unsigned short>(DSurface::Build_Hicolor_Pixel(
                blend(rgb.Get_Red(), 16), blend(rgb.Get_Green(), 8), blend(rgb.Get_Blue(), 0)));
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
