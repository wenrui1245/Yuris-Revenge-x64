// SPDX-License-Identifier: GPL-3.0-or-later
#include "palette_scale.h"
#include <windows.h>
#include <array>
#include <cstdio>
#include <algorithm>

extern "C" { unsigned char PaletteInterpolationTable[256][256]; }

int main()
{
    static_assert(sizeof(void*) == 8);
    // Deliberately asymmetric: catches swapped high/low lookup indices.
    for (int next = 0; next < 256; ++next)
        for (int current = 0; current < 256; ++current)
            PaletteInterpolationTable[next][current] = static_cast<unsigned char>(current + 2 * next);
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    auto* allocation = static_cast<unsigned char*>(VirtualAlloc(nullptr, info.dwPageSize * 2,
        MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!allocation) return 1;
    DWORD previous;
    if (!VirtualProtect(allocation + info.dwPageSize, info.dwPageSize, PAGE_NOACCESS, &previous)) {
        VirtualFree(allocation, 0, MEM_RELEASE);
        return 1;
    }
    auto* source = allocation + info.dwPageSize - 8;
    const std::array<unsigned char, 8> pixels{1, 2, 3, 4, 5, 6, 7, 8};
    std::copy(pixels.begin(), pixels.end(), source);
    const std::array<unsigned char, 8> first{1, 5, 2, 8, 3, 11, 4, 0};
    const std::array<unsigned char, 8> second{5, 17, 6, 20, 7, 23, 8, 0};
    const std::array<unsigned char, 8> between{11, 39, 14, 48, 17, 57, 20, 0};
    using Entry = void(*)(unsigned char*, unsigned char*, int, int, int);
    const std::array<Entry, 3> entries{Asm_Interpolate, Asm_Interpolate_Line_Double,
        Asm_Interpolate_Line_Interpolate};
    bool ok = true;
    for (std::size_t mode = 0; mode < entries.size(); ++mode) {
        std::array<unsigned char, 50> output;
        output.fill(0xCD);
        entries[mode](source, output.data() + 1, 2, 4, 24);
        for (int row = 0; row < 4; ++row) {
            for (int x = 0; x < 12; ++x) {
                unsigned char expected = 0xCD;
                if (x < 8 && (!(row & 1) || mode != 0)) {
                    expected = row < 2 ? first[x] : second[x];
                    if (row == 1 && mode == 2) expected = between[x];
                }
                ok &= output[1 + row * 12 + x] == expected;
            }
        }
        ok &= output.front() == 0xCD && output.back() == 0xCD;
        auto before = output;
        entries[mode](nullptr, output.data(), 2, 4, 24);
        entries[mode](source, output.data(), 0, 4, 24);
        entries[mode](source, output.data(), 2, 4, 6);
        ok &= before == output;
    }
    // A single pixel at the protected boundary must not fetch another row/pixel.
    std::array<unsigned char, 4> tiny{};
    Asm_Interpolate_Line_Interpolate(source + 7, tiny.data(), 1, 1, 4);
    ok &= tiny == std::array<unsigned char, 4>{8, 0, 8, 0};
    const std::array<unsigned char, 8> padded{1, 2, 3, 99, 4, 5, 6, 99};
    std::array<unsigned char, 24> odd{};
    PaletteScale::Scale(padded.data(), odd.data(), 2, 3, 4, 6, PaletteScale::Rows::Double);
    ok &= odd == std::array<unsigned char, 24>{1,5,2,8,3,0,1,5,2,8,3,0,
        4,14,5,17,6,0,4,14,5,17,6,0};
    VirtualFree(allocation, 0, MEM_RELEASE);
    if (!ok) { std::fputs("Native palette interpolation checks failed.\n", stderr); return 1; }
    std::puts("x64 interpolation: three entries, lookup order, pitch, edges and protected source bounds passed.");
    return 0;
}
