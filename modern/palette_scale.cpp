// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#include "palette_scale.h"
#include <cstddef>
#include <cstdint>

extern "C" unsigned char PaletteInterpolationTable[256][256];

namespace {
unsigned char Pixel(const unsigned char* row, int width, std::size_t column)
{
    const auto x = column / 2;
    if ((column & 1) == 0) return row[x];
    // The x86 lookup index is low=current, high=next, not the reverse.
    return x + 1 < static_cast<std::size_t>(width)
        ? PaletteInterpolationTable[row[x + 1]][row[x]] : 0;
}
}

void PaletteScale::Scale(const unsigned char* source, unsigned char* destination,
    int height, int width, int sourcePitch, int destinationPitch, Rows mode)
{
    if (!source || !destination || height <= 0 || width <= 0 || sourcePitch < width
        || destinationPitch < 2LL * width) return;
    const auto columns = static_cast<std::size_t>(width) * 2;
    for (int y = 0; y < height; ++y) {
        const auto* row = source + static_cast<std::size_t>(y) * sourcePitch;
        auto* top = destination + static_cast<std::size_t>(y) * 2 * destinationPitch;
        auto* bottom = top + destinationPitch;
        const bool hasNext = y + 1 < height;
        const auto* next = hasNext ? row + sourcePitch : row;
        for (std::size_t x = 0; x < columns; ++x) {
            const auto value = Pixel(row, width, x);
            top[x] = value;
            // The old vertical ASM tail reads beyond the supplied last row.
            // Extend the last valid row instead, and initialize both output rows.
            if (mode == Rows::Double || (mode == Rows::Interpolate && !hasNext)) {
                bottom[x] = value;
            } else if (mode == Rows::Interpolate) {
                bottom[x] = PaletteInterpolationTable[Pixel(next, width, x)][value];
            }
        }
    }
}

namespace {
void LegacyEntry(unsigned char* source, unsigned char* destination, int height,
    int width, int rowPairPitch, PaletteScale::Rows mode)
{
    // Callers pass twice the destination row pitch to all three ASM entries.
    if (rowPairPitch <= 0 || (rowPairPitch & 1)) return;
    PaletteScale::Scale(source, destination, height, width, width, rowPairPitch / 2, mode);
}
}

extern "C" void Asm_Interpolate(unsigned char* s, unsigned char* d, int h, int w, int pitch)
{ LegacyEntry(s, d, h, w, pitch, PaletteScale::Rows::Scanlines); }
extern "C" void Asm_Interpolate_Line_Double(unsigned char* s, unsigned char* d, int h, int w, int pitch)
{ LegacyEntry(s, d, h, w, pitch, PaletteScale::Rows::Double); }
extern "C" void Asm_Interpolate_Line_Interpolate(unsigned char* s, unsigned char* d, int h, int w, int pitch)
{ LegacyEntry(s, d, h, w, pitch, PaletteScale::Rows::Interpolate); }
