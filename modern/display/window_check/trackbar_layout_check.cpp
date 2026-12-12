// SPDX-License-Identifier: GPL-3.0-or-later
#include "../trackbar_layout.h"

#include <cstdio>

using YR::Display::TrackBarLayout;

int main()
{
    // The dialog can set a value at native size before applying its game layout.
    constexpr TrackBarLayout initial(271, false);
    constexpr TrackBarLayout resized(184, false);
    static_assert(initial.ThumbOffset(2, 2) == 258);
    static_assert(resized.ThumbOffset(1, 1) == 171);
    static_assert(resized.ThumbOffset(1, 2) == 85);
    static_assert(resized.ThumbOffset(2, 2) == 171);
    static_assert(resized.ThumbOffset(6, 6) == 171);
    static_assert(resized.ThumbOffset(0, 6) == 0);
    static_assert(resized.IndexAt(7, 1) == 0 && resized.IndexAt(178, 1) == 1);
    static_assert(resized.IndexAt(92, 2) == 1 && resized.IndexAt(178, 2) == 2);
    static_assert(resized.IndexAt(-2, 6) == 0 && resized.IndexAt(240, 6) == 6);

    constexpr TrackBarLayout volume(182, true);
    static_assert(volume.numberWidth == 50 && volume.travel == 119);
    static_assert(volume.ThumbOffset(6, 10) == 71 && volume.IndexAt(78, 10) == 6);
    static_assert(volume.ThumbOffset(8, 10) == 95 && volume.IndexAt(102, 10) == 8);
    static_assert(volume.ThumbOffset(10, 10) + 1 + TrackBarLayout::GripWidth == 132);
    static_assert(TrackBarLayout(182, false).ThumbOffset(10, 10) == 169);
    // The 800x600 options dialog places each numeric readout in the last 50 pixels.
    constexpr TrackBarLayout compact(128, true);
    static_assert(compact.ThumbOffset(6, 10) == 39 && compact.IndexAt(46, 10) == 6);
    static_assert(compact.ThumbOffset(8, 10) == 52 && compact.IndexAt(59, 10) == 8);
    static_assert(compact.ThumbOffset(10, 10) + 1 + TrackBarLayout::GripWidth == 78);
    static_assert(volume.IndexAt(120, 0) == 0 && volume.ThumbOffset(1, 0) == 0);
    static_assert(TrackBarLayout(52, true).ThumbOffset(1, 1) == 0);
    static_assert(TrackBarLayout(52, true).IndexAt(15, 1) == 0);
    std::puts("PASS: trackbar grip placement and input after resizing and changing numeric labels");
}
