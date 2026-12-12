// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace YR::Display {

// Top-left logical pixel after hotspot adjustment. Input data is borrowed for Draw only.
struct CursorView {
    int x{}, y{};
    unsigned width{}, height{};
    const unsigned char* indices{};
    const unsigned short* palette{};
};

} // namespace YR::Display
