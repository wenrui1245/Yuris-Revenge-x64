// SPDX-License-Identifier: GPL-3.0-or-later
#include "spotlight_brighten.h"

#include <array>
#include <cstdio>
#include <cstring>

namespace {

struct Format {
    const char* name;
    SpotlightBrighten* scalar;
    SpotlightBrightenTable* table;
    unsigned short green;
    int expandedGreen;
    unsigned short scalarGreen;
    unsigned short tableGreen;
    unsigned short scalarWhite;
    unsigned short tableWhite;
    int expandedBlue;
};

constexpr Format formats[] = {
    {"555", Brighten_Color_555, MMX_Brighten_Color_555, 0x0140, 80, 0x01E0, 0x01E0, 0x7FFF, 0x7FFF, 40},
    {"556", Brighten_Color_556, MMX_Brighten_Color_556, 0x0280, 80, 0x03C0, 0x0780, 0xFFFF, 0xFFFF, 20},
    {"565", Brighten_Color_565, MMX_Brighten_Color_565, 0x0140, 40, 0x01E0, 0x01E0, 0xFFFF, 0xFFFF, 40},
    {"655", Brighten_Color_655, MMX_Brighten_Color_655, 0x0140, 80, 0x01E0, 0x0060, 0xFFFF, 0xFE7F, 40},
};

void PutPixel(unsigned char* bytes, unsigned short color)
{
    std::memcpy(bytes, &color, sizeof(color));
}

bool CheckRows(const Format& format, bool table, bool reverse)
{
    constexpr int lightPitch = 5;
    constexpr int pixelPitch = 9;
    std::array<unsigned char, 2 * lightPitch> light{0xA5, 0, 128, 255, 0xA5, 0xA5, 255, 64, 0, 0xA5};
    const auto originalLight = light;
    alignas(unsigned short) std::array<unsigned char, 2 * pixelPitch + 2> dest;
    dest.fill(0x5A);
    PutPixel(dest.data() + 2, 0xCAFE);
    PutPixel(dest.data() + 4, format.green);
    PutPixel(dest.data() + 6, 0xFFFF);
    PutPixel(dest.data() + 11, 0);
    PutPixel(dest.data() + 13, 5);
    PutPixel(dest.data() + 15, 0x8000);
    auto expected = dest;
    PutPixel(expected.data() + 4, table ? format.tableGreen : format.scalarGreen);
    PutPixel(expected.data() + 6, table ? format.tableWhite : format.scalarWhite);
    PutPixel(expected.data() + 13, 6);

    auto* firstLight = light.data() + 1 + (reverse ? lightPitch : 0);
    auto* firstPixel = reinterpret_cast<unsigned short*>(dest.data() + 2 + (reverse ? pixelPitch : 0));
    const int srcStride = reverse ? -lightPitch : lightPitch;
    const int dstStride = reverse ? -pixelPitch : pixelPitch;
    if (table) {
        std::array<int, 65536> colors{};
        colors[format.green] = format.expandedGreen << 8;
        colors[5] = format.expandedBlue;
        colors[0xFFFF] = 0x00FCFCFC;
        format.table(firstLight, firstPixel, srcStride, dstStride, 3, 2, colors.data());
    } else {
        format.scalar(firstLight, firstPixel, srcStride, dstStride, 3, 2);
    }
    return expected == dest && originalLight == light;
}

} // namespace

int main()
{
    for (const auto& format : formats) {
        for (bool table : {false, true}) {
            for (bool reverse : {false, true}) {
                if (!CheckRows(format, table, reverse)) {
                    std::fprintf(stderr, "RGB%s spotlight failed (%s, %s pitch)\n",
                        format.name, table ? "table" : "scalar", reverse ? "negative" : "positive");
                    return 1;
                }
            }
        }
        format.scalar(nullptr, nullptr, 0, 0, 0, 2);
        format.table(nullptr, nullptr, 0, 0, 2, 0, nullptr);
    }
}
