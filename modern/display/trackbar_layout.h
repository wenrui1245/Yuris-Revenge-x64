// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace YR::Display {

// The artwork leaves one pixel before the twelve-pixel grip.
struct TrackBarLayout {
    static constexpr int GripWidth = 12;
    static constexpr int NumberWidth = 50;
    const int numberWidth;
    const int travel;

    constexpr TrackBarLayout(int width, bool numbers)
        : numberWidth(numbers ? NumberWidth : 0),
          travel(width > numberWidth + GripWidth + 1 ? width - numberWidth - GripWidth - 1 : 0)
    {}

    // The stored value is relative to the lower bound.
    constexpr int ThumbOffset(int value, int range) const
    {
        if (range <= 0 || value <= 0) return 0;
        if (value >= range) return travel;
        return static_cast<int>(static_cast<long long>(value) * travel / range);
    }

    // Preserve the game's equal-width selection buckets for clicks and drags.
    constexpr int IndexAt(int x, int range) const
    {
        constexpr int firstCenter = 1 + GripWidth / 2;
        if (travel == 0 || range <= 0 || x <= firstCenter) return 0;
        const int offset = x - firstCenter;
        if (offset >= travel) return range;
        return static_cast<int>((range + 1LL) * offset / travel);
    }
};

} // namespace YR::Display
