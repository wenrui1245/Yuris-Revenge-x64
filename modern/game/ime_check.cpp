// SPDX-License-Identifier: GPL-3.0-or-later
#include <windows.h>
#include <cstdio>

namespace OwnerDraw { wchar_t ConvertIMECharToWide(WPARAM, LPARAM); }

int main()
{
    static_assert(sizeof(WPARAM) == 8 && sizeof(LPARAM) == 8);
    const auto high = static_cast<LPARAM>(UINT_PTR{1} << 40);
    if (OwnerDraw::ConvertIMECharToWide('A', high) != L'A'
        || OwnerDraw::ConvertIMECharToWide('z', -high) != L'z'
        || OwnerDraw::ConvertIMECharToWide(0, high) != 0) return 1;
    std::puts("x64 IME: actual native entry point links and converts characters.");
    return 0;
}
