// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2025 Electronic Arts Inc.; 2026 ra2-decomp contributors
// Derived from src/lzo1x_d.cpp; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once
#include <span>
#include <cstdint>

namespace SaveLZO {
// LZO1X token decoding with explicit input, output and back-reference limits.
inline int Decode(std::span<const std::uint8_t> in, std::span<std::uint8_t> out)
{
    struct Invalid {};
    size_t ip = 0, op = 0, t = 0, distance = 0;
    auto byte = [&]() -> size_t { if (ip == in.size()) throw Invalid{}; return in[ip++]; };
    auto literals = [&](size_t n) {
        if (n > in.size() - ip || n > out.size() - op) throw Invalid{};
        for (size_t i = 0; i < n; ++i) out[op++] = in[ip++];
    };
    auto match = [&](size_t n, size_t back) {
        if (!back || back > op || n > out.size() - op) throw Invalid{};
        for (size_t i = 0; i < n; ++i) { out[op] = out[op - back]; ++op; }
    };
    auto extend = [&](size_t base) {
        size_t b;
        while ((b = byte()) == 0) { base += 255; if (base > out.size()) throw Invalid{}; }
        return base + b;
    };
    try {
        if (in.empty()) return -1;
        if (in[0] > 17) { t = byte() - 17; goto first_literals; }
        for (;;) {
            t = byte();
            if (t >= 16) goto large_match;
            if (t == 0) t = extend(15);
            literals(3);
first_literals:
            literals(t);
            t = byte();
            if (t >= 16) goto large_match;
            distance = 1 + 0x800 + (t >> 2) + (byte() << 2);
            match(3, distance);
            goto match_done;
            for (;;) {
                if (t < 16) {
                    distance = 1 + (t >> 2) + (byte() << 2);
                    match(2, distance);
                } else {
large_match:
                    if (t >= 64) {
                        distance = 1 + ((t >> 2) & 7) + (byte() << 3);
                        t = (t >> 5) - 1;
                    } else if (t >= 32) {
                        t &= 31;
                        if (!t) t = extend(31);
                        distance = 1 + (byte() >> 2);
                        distance += byte() << 6;
                    } else {
                        distance = (t & 8) << 11;
                        t &= 7;
                        if (!t) t = extend(7);
                        distance += byte() >> 2;
                        distance += byte() << 6;
                        if (!distance) return t == 1 && ip == in.size() ? static_cast<int>(op) : -1;
                        distance += 0x4000;
                    }
                    match(t + 2, distance);
                }
match_done:
                t = in[ip - 2] & 3;
                if (!t) break;
                literals(t);
                t = byte();
            }
        }
    } catch (Invalid) { return -1; }
}
}
