// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Entry points shared with SpotLightClass::Draw_It.
using SpotlightBrighten = void __cdecl(unsigned char* light, unsigned short* pixels,
    int lightPitch, int pixelPitch, int width, int height);
using SpotlightBrightenTable = void __cdecl(unsigned char* light, unsigned short* pixels,
    int lightPitch, int pixelPitch, int width, int height, int* colors);

extern "C" {
    SpotlightBrighten Brighten_Color_555;
    SpotlightBrighten Brighten_Color_556;
    SpotlightBrighten Brighten_Color_565;
    SpotlightBrighten Brighten_Color_655;
    SpotlightBrightenTable MMX_Brighten_Color_555;
    SpotlightBrightenTable MMX_Brighten_Color_556;
    SpotlightBrightenTable MMX_Brighten_Color_565;
    SpotlightBrightenTable MMX_Brighten_Color_655;
}
