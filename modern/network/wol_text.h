// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <vector>
#include <string>

namespace NetworkWOL {
inline std::vector<unsigned short> Text(const wchar_t *text)
{
    static_assert(sizeof(wchar_t) == 2 && sizeof(unsigned short) == 2);
    std::vector<unsigned short> result;
    if (text) while (*text) result.push_back(static_cast<unsigned short>(*text++));
    result.push_back(0);
    return result;
}
inline std::wstring Text(const unsigned short *text)
{
    std::wstring result;
    if (text) while (*text) result.push_back(static_cast<wchar_t>(*text++));
    return result;
}
}
