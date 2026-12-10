// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

// Match LightConvertClass::Apply_Tint's existing assembly entry points.
extern "C" {
    void __cdecl Adjust_Color_555(void* palette, void* translator, int red, int green, int blue, int intensity, bool* mask);
    void __cdecl Adjust_Color_556(void* palette, void* translator, int red, int green, int blue, int intensity, bool* mask);
    void __cdecl Adjust_Color_565(void* palette, void* translator, int red, int green, int blue, int intensity, bool* mask);
    void __cdecl Adjust_Color_655(void* palette, void* translator, int red, int green, int blue, int intensity, bool* mask);
}
