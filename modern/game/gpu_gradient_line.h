// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "display/dx11_sprite_raster.h"
#include "dsurface.h"
#include <algorithm>
#include <bit>
#include <cmath>

namespace YR::Display {

inline void Advance_Gradient(float& position, float& step)
{
    position += step;
    if (position < 0.0f && step < 0.0f) {
        position = 0.0f;
        step = -step;
    } else if (position > 1.0f && step > 0.0f) {
        position = 1.0f;
        step = -step;
    }
}

// The caller chains both float outputs across edges. Repeated float addition
// and strict endpoint reversal cannot be replaced with step*count. Advance
// only this scalar state on the CPU, recording one phase per 32-step block.
template<class Emit>
void Build_Gradient_Line(const Point2D& start, const Point2D& end, unsigned from, unsigned to,
    float& step, float& position, unsigned firstRow, Emit emit)
{
    const int dx = end.X - start.X, dy = std::abs(end.Y - start.Y);
    const bool steep = dy >= dx, up = end.Y < start.Y;
    const int major = (std::max)(dx, dy), minor = (std::min)(dx, dy);
    const int divisor = (std::max)(1, major), bias = (divisor - 1) / 2;
    const SpriteRasterRow slope{0, 0, std::bit_cast<unsigned>(std::abs(step)), int(to), 0,
        unsigned(minor), unsigned(divisor)};
    float p = position, rate = step;
    for (int first = 0; first <= major; first += 32) {
        const int last = (std::min)(first + 31, major);
        const int numerator = first * minor + bias;
        const int lo = numerator / divisor, hi = (last * minor + bias) / divisor;
        const int x = start.X + (steep ? lo : first);
        const int y = start.Y + (up ? -(steep ? last : hi) : (steep ? first : lo));
        const unsigned flags = unsigned(steep) | (unsigned(up) << 1) | (unsigned(rate < 0) << 2);
        const SpriteRasterCommand c{x, y, (steep ? hi - lo : last - first) + 1,
            (steep ? last - first : hi - lo) + 1, firstRow, p == 0 ? 0u : std::bit_cast<unsigned>(p),
            flags, numerator - lo * divisor, from, SceneRasterMode::PingPongGradient, 0};
        emit(c, slope, first == 0);
        for (int i = first; i <= last; ++i) Advance_Gradient(p, rate);
    }
    position = p;
    step = rate;
}

inline void Replay_Gradient_Line(const SpriteRasterCommand& c, const SpriteRasterRow& slope,
    unsigned short* pixels, int pitch, unsigned short* copy = nullptr, int copyPitch = 0)
{
    const auto unpack = [](unsigned color) {
        return RGBClass((color >> 16) & 255, (color >> 8) & 255, color & 255);
    };
    const auto from = unpack(c.tint), to = unpack(slope.baseZ);
    float p = std::bit_cast<float>(c.shadeOffset), rate = std::bit_cast<float>(slope.depthOffset);
    if (c.paletteOffset & 4) rate = -rate;
    const bool steep = c.paletteOffset & 1, up = c.paletteOffset & 2;
    const int count = steep ? c.height : c.width;
    for (int i = 0; i < count; ++i) {
        const int minor = (i * slope.firstColumn + c.baseZ) / slope.pixelCount;
        const int x = steep ? minor : i, row = steep ? i : minor;
        const int y = up ? c.height - 1 - row : row;
        RGBClass rgb;
        const auto color = static_cast<unsigned short>(DSurface::Build_Hicolor_Pixel(rgb.Lerp(from, to, p)));
        if (pixels) pixels[y * pitch + x] = color;
        if (copy) copy[y * copyPitch + x] = color;
        Advance_Gradient(p, rate);
    }
}

} // namespace YR::Display
