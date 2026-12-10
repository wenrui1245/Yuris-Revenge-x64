// SPDX-License-Identifier: GPL-3.0-or-later
#include "raster_rows.h"

#include <array>
#include <iostream>
#include <stdexcept>

#include "always.h"
#include "blitblit.h"

namespace {

void Require(bool passed, const char* message)
{
    if (!passed) {
        throw std::runtime_error(message);
    }
}

void CheckTransparentBlits()
{
    const std::array<unsigned char, 5> source{0, 1, 0, 2, 3};
    std::array<unsigned char, 5> raw{7, 7, 7, 7, 7};
    BlitTrans<unsigned char> transparent;
    transparent.BlitForward(raw.data(), source.data(), static_cast<int>(source.size()));
    Require(raw == std::array<unsigned char, 5>{7, 1, 7, 2, 3}, "transparent byte blit");

    std::array<unsigned short, 256> palette{};
    palette[0] = 0x789a;
    palette[1] = 0x8123;
    palette[2] = 0xa456;
    palette[3] = 0xffff;
    palette[4] = 0x2222;
    std::array<unsigned short, 5> translated{7, 7, 7, 7, 7};
    BlitTransXlat<unsigned short> translation(palette.data());
    translation.BlitForward(translated.data(), source.data(), static_cast<int>(source.size()));
    Require(translated == std::array<unsigned short, 5>{7, 0x8123, 7, 0xa456, 0xffff},
        "paletted 16-bit transparent blit");

    std::array<unsigned char, 256> remap{};
    remap[1] = 4;
    remap[2] = 0;
    remap[3] = 1;
    std::array<unsigned short, 5> remapped{7, 7, 7, 7, 7};
    BlitTransRemapXlat<unsigned short> remapping(remap.data(), palette.data());
    remapping.BlitForward(remapped.data(), source.data(), static_cast<int>(source.size()));
    Require(remapped == std::array<unsigned short, 5>{7, 0x2222, 7, 0x789a, 7},
        "16-bit remap preserves source transparency and skips the retail tail pixel");
    remapping.BlitForward(remapped.data(), source.data() + 1, 1);
    remapping.BlitForward(remapped.data(), source.data() + 1, 0);
    Require(remapped[0] == 7, "empty and single-pixel 16-bit remap");
}

void CheckHicolorFill(int offset, int pitch, int width, int height)
{
    constexpr unsigned char padding = 0x6d;
    constexpr std::uint16_t color = 0xca91;
    alignas(std::uint16_t) std::array<unsigned char, 24> buffer;
    buffer.fill(padding);
    Raster::FillHicolorRows(buffer.data() + offset, pitch, width, height, color);
    auto expected = std::array<unsigned char, 24>{};
    expected.fill(padding);
    for (int row = 0; row < height; ++row) {
        for (int pixel = 0; pixel < width; ++pixel) {
            const int index = offset + row * pitch + pixel * 2;
            expected[index] = 0x91;
            expected[index + 1] = 0xca;
        }
    }
    Require(buffer == expected, "16-bit fill respects width, row stride and guard bytes");
}

} // namespace

int main()
{
    try {
        CheckTransparentBlits();
        CheckHicolorFill(0, 8, 3, 3);
        CheckHicolorFill(2, 7, 3, 3);
        CheckHicolorFill(1, 8, 2, 2);
        CheckHicolorFill(3, 6, 1, 2);
        CheckHicolorFill(1, 7, 0, 1);
        CheckHicolorFill(16, -7, 3, 3);
        std::cout << "Software raster checks passed (" << sizeof(void*) * 8 << "-bit)\n";
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
