// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#include <windows.h>
#include <cstring>

namespace OwnerDraw {

wchar_t ConvertIMECharToWide(WPARAM wparam, LPARAM)
{
    char bytes[3]{};
    if (wparam & 0xFF00) {
        bytes[0] = static_cast<char>(wparam >> 8);
        bytes[1] = static_cast<char>(wparam);
    } else {
        bytes[0] = static_cast<char>(wparam);
    }
    wchar_t character = 0;
    const int converted = MultiByteToWideChar(CP_ACP, 0, bytes,
        static_cast<int>(std::strlen(bytes)), &character, 1);
    return converted == 1 ? character : 0;
}

} // namespace OwnerDraw
