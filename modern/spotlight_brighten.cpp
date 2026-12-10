// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Derived from the brightening macros in src/winasm.asm. EA's GPL Section 7 terms apply (COPYING.md).

#include "spotlight_brighten.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace {

template<unsigned Bits>
unsigned BrightenChannel(unsigned component, unsigned factor)
{
    constexpr unsigned max = (1u << Bits) - 1;
    return std::min(((component & max) * factor) >> 8, max);
}

template<unsigned RedBits, unsigned GreenBits, unsigned BlueBits, bool UseColorTable>
unsigned short BrightenPixel(unsigned short pixel, unsigned factor, const int* colors)
{
    constexpr unsigned redPosition = GreenBits + BlueBits;
    if constexpr (!UseColorTable) {
        const auto red = BrightenChannel<RedBits>(pixel >> redPosition, factor);
        const auto green = BrightenChannel<GreenBits>(pixel >> BlueBits, factor);
        const auto blue = BrightenChannel<BlueBits>(pixel, factor);
        return static_cast<unsigned short>((red << redPosition) | (green << BlueBits) | blue);
    } else {
        const auto rgb = static_cast<unsigned>(colors[pixel]);
        const auto red = BrightenChannel<8>(rgb >> 16, factor);
        const auto green = BrightenChannel<8>(rgb >> 8, factor);
        const auto blue = BrightenChannel<8>(rgb, factor);
        const auto packedRed = (red >> (8 - RedBits)) << redPosition;
        const auto packedBlue = blue >> (8 - BlueBits);

        // These two x86 MMX formats used different green packing than the scalar path.
        if constexpr (BlueBits == 6) {
            return static_cast<unsigned short>(packedRed | ((green >> 2) << 6) | packedBlue);
        } else if constexpr (RedBits == 6) {
            return static_cast<unsigned short>(packedRed | (((green >> 2) << 4) & 0x0260) | packedBlue);
        } else {
            return static_cast<unsigned short>(packedRed | ((green >> (8 - GreenBits)) << BlueBits) | packedBlue);
        }
    }
}

template<unsigned RedBits, unsigned GreenBits, unsigned BlueBits, bool UseColorTable>
void BrightenRows(const unsigned char* light, unsigned short* pixels, int lightPitch,
    int pixelPitch, int width, int height, const int* colors = nullptr)
{
    if (width <= 0 || height <= 0) {
        return;
    }

    auto* dest = reinterpret_cast<unsigned char*>(pixels);
    for (int y = 0; y < height; ++y) {
        const auto* lightRow = light + static_cast<std::ptrdiff_t>(y) * lightPitch;
        auto* pixelRow = dest + static_cast<std::ptrdiff_t>(y) * pixelPitch;
        for (int x = 0; x < width; ++x) {
            const unsigned amount = lightRow[x];
            if (amount != 0) {
                unsigned short pixel;
                auto* address = pixelRow + x * sizeof(pixel);
                std::memcpy(&pixel, address, sizeof(pixel));
                pixel = BrightenPixel<RedBits, GreenBits, BlueBits, UseColorTable>(pixel, 256 + amount, colors);
                std::memcpy(address, &pixel, sizeof(pixel));
            }
        }
    }
}

} // namespace

void __cdecl Brighten_Color_555(unsigned char* light, unsigned short* pixels, int lightPitch, int pixelPitch, int width, int height)
{
    BrightenRows<5, 5, 5, false>(light, pixels, lightPitch, pixelPitch, width, height);
}

void __cdecl Brighten_Color_556(unsigned char* light, unsigned short* pixels, int lightPitch, int pixelPitch, int width, int height)
{
    BrightenRows<5, 5, 6, false>(light, pixels, lightPitch, pixelPitch, width, height);
}

void __cdecl Brighten_Color_565(unsigned char* light, unsigned short* pixels, int lightPitch, int pixelPitch, int width, int height)
{
    BrightenRows<5, 6, 5, false>(light, pixels, lightPitch, pixelPitch, width, height);
}

void __cdecl Brighten_Color_655(unsigned char* light, unsigned short* pixels, int lightPitch, int pixelPitch, int width, int height)
{
    BrightenRows<6, 5, 5, false>(light, pixels, lightPitch, pixelPitch, width, height);
}

void __cdecl MMX_Brighten_Color_555(unsigned char* light, unsigned short* pixels, int lightPitch, int pixelPitch, int width, int height, int* colors)
{
    BrightenRows<5, 5, 5, true>(light, pixels, lightPitch, pixelPitch, width, height, colors);
}

void __cdecl MMX_Brighten_Color_556(unsigned char* light, unsigned short* pixels, int lightPitch, int pixelPitch, int width, int height, int* colors)
{
    BrightenRows<5, 5, 6, true>(light, pixels, lightPitch, pixelPitch, width, height, colors);
}

void __cdecl MMX_Brighten_Color_565(unsigned char* light, unsigned short* pixels, int lightPitch, int pixelPitch, int width, int height, int* colors)
{
    BrightenRows<5, 6, 5, true>(light, pixels, lightPitch, pixelPitch, width, height, colors);
}

void __cdecl MMX_Brighten_Color_655(unsigned char* light, unsigned short* pixels, int lightPitch, int pixelPitch, int width, int height, int* colors)
{
    BrightenRows<6, 5, 5, true>(light, pixels, lightPitch, pixelPitch, width, height, colors);
}
