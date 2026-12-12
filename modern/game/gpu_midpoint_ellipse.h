// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cmath>

namespace YR::Display {

// A quadrant is split at the change of major axis. XSurface tests
// i*b² < j*a² on the flat arc and <= on the steep arc.
struct MidpointArc {
    int a, b;
    long long a2 = 1LL * a * a, b2 = 1LL * b * b;

    int Across(int i) const
    {
        // The root only estimates the block boundary. Correct the half-pixel
        // decision in integers, including the original truncated a²/4.
        const auto n = (a2 - 1LL * i * i) * b2;
        int j = int(std::sqrt(double(n) / double(a2)) + 0.5);
        const auto d = a2 * j * (j - 1) + a2 / 4 - n;
        if (d >= 0 && j) --j;
        else if (d + 2 * a2 * j < 0) ++j;
        return j;
    }

    int Past(bool steep) const
    {
        // The derivative crosses once. Locate that boundary once per arc,
        // without iterating over the samples or constructing row masks.
        int lo = 0, hi = a;
        while (lo + 1 < hi) {
            const int i = (lo + hi) / 2;
            if (i * b2 < Across(i) * a2 + int(steep)) lo = i;
            else hi = i;
        }
        return hi;
    }
};

} // namespace YR::Display
