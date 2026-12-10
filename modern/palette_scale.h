// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace PaletteScale {
enum class Rows { Scanlines, Double, Interpolate };
void Scale(const unsigned char* source, unsigned char* destination, int height, int width,
           int sourcePitch, int destinationPitch, Rows mode);
}
extern "C" {
void Asm_Interpolate(unsigned char*, unsigned char*, int, int, int);
void Asm_Interpolate_Line_Double(unsigned char*, unsigned char*, int, int, int);
void Asm_Interpolate_Line_Interpolate(unsigned char*, unsigned char*, int, int, int);
}
