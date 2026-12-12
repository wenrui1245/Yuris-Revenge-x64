// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>

#include <cstdint>
#include <cstring>

namespace YR::Display {

enum class MenuItem : unsigned {
    Decoration, Detail, Difficulty, Scroll, Music, Sound, Voice, Count
};

inline constexpr unsigned MenuTextureLimit = 128;

// TrackBarHandler draws the number bevel after the grip, even for the empty
// number field. Its outer left edge is one pixel inside the track in that case.
inline constexpr RECT Clip_Menu_Grip_To_Track(RECT grip, LONG trackRight, bool showNumbers) noexcept
{
    const LONG bevelLeft = trackRight - (showNumbers ? 0 : 1);
    if (grip.right > bevelLeft) grip.right = bevelLeft;
    return grip;
}

bool Game_Menu_Enabled() noexcept;

// The game window thread owns these calls. A successful upload consumes the
// borrowed rows and optional 256-entry RGB565 palette before returning.
bool Menu_Grip_Ready(HWND dialog) noexcept;
bool Upload_Menu_Grip(HWND dialog, SIZE size, const void* pixels, unsigned pitch);
bool Set_Menu_Grip(HWND dialog, HWND control, MenuItem item, RECT area, int disabledAlpha);
bool Set_Menu_Decoration(HWND dialog, HWND control, RECT area, const std::uint8_t* indices,
    const std::uint16_t* palette);
void Remove_Game_Menu_Item(HWND window) noexcept;

// Supplied by the owner-draw implementation. The drop list and tooltip
// may be painted after an otherwise visible control.
HWND Active_Game_Menu(RECT (&occlusion)[2]) noexcept;

// Native SHP rows have a two-byte length including the header. Their zero
// tokens skip transparent pixels. The caller owns the trusted SHP resource.
inline bool Decode_Menu_Shp_Rows(const std::uint8_t* source, unsigned width, unsigned height,
    std::uint8_t* indices) noexcept
{
    for (unsigned y = 0; y < height; ++y) {
        const unsigned length = source[0] | (unsigned(source[1]) << 8);
        if (length < 2 || length > 2 + 2 * width) return false;
        const auto* end = source + length;
        source += 2;
        unsigned x = 0;
        while (source != end) {
            const auto index = *source++;
            if (x == width) return false;
            if (index) {
                indices[x++] = index;
            } else {
                if (source == end) return false;
                const unsigned skip = *source++;
                if (skip == 0 || skip > width - x) return false;
                std::memset(indices + x, 0, skip);
                x += skip;
            }
        }
        std::memset(indices + x, 0, width - x);
        indices += width;
    }
    return true;
}

} // namespace YR::Display
