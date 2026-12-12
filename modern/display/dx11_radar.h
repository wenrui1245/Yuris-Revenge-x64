// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace YR::Display {

// Logical radar inputs. No game pointers, rendered pixels or device-owned storage.
// Each terrain record stores the fractional footprint and the original RGB triples
// for just this sample. Local redraws restart floating point accumulation at the
// dirty origin. Neighbours outside the patch must retain their *old* samples even
// when rounding the aspect ratio makes the footprints overlap.
struct RadarLayer {
    unsigned width{}, height{}, stride{}; // stride in DWORDs per output sample
    std::uint64_t revision{}, previous{};
    unsigned left{}, top{}, right{}, bottom{};
    float stepX{}, stepY{}, inverseArea{};
    std::vector<unsigned> words;

    bool Valid(unsigned w, unsigned h) const
    {
        return width == w && height == h && w && h && w <= 140 && h <= 108 &&
            left < right && right <= w && top < bottom && bottom <= h &&
            revision && stride && stride <= 65536 && words.size() <= 2 * 1024 * 1024 &&
            words.size() == std::size_t(w) * h * stride;
    }
};

struct RadarMap {
    static constexpr unsigned Ground = 0, Fog = 1u << 24, Black = 2u << 24,
        House = 3u << 24, Flash = 4u << 24, Ink = 5u << 24;
    std::shared_ptr<const RadarLayer> terrain, dots;

    bool Valid(unsigned w, unsigned h) const
    {
        return terrain && dots && terrain->Valid(w, h) && dots->Valid(w, h) &&
            dots->stride == 1 && terrain->stride >= 6;
    }

    static unsigned Pack(unsigned r, unsigned g, unsigned b)
    {
        return (r >> 3 << 11) | (g >> 2 << 5) | (b >> 3);
    }

    // Only called on explicit software access or a failed/disabled submission.
    unsigned Ground_Color(unsigned index) const
    {
        const auto* entry = terrain->words.data() + std::size_t(index) * terrain->stride;
        float edges[4];
        std::memcpy(edges, entry, sizeof(edges));
        const unsigned nx = entry[4] & 65535u, ny = entry[4] >> 16;
        const auto* rgb = reinterpret_cast<const unsigned char*>(entry + 5);
        float r = 0, g = 0, b = 0;
        for (unsigned y = 0; y < ny; ++y) {
            const float wy = ny == 1 ? terrain->stepY : y == 0 ? edges[2] : y + 1 == ny ? edges[3] : 1.0f;
            for (unsigned x = 0; x < nx; ++x, rgb += 3) {
                const float wx = nx == 1 ? terrain->stepX : x == 0 ? edges[0] : x + 1 == nx ? edges[1] : 1.0f;
                const float weight = wx * wy * terrain->inverseArea;
                r += rgb[0] * weight;
                g += rgb[1] * weight;
                b += rgb[2] * weight;
            }
        }
        return Pack((std::min)(255u, unsigned(r + 0.5)), (std::min)(255u, unsigned(g + 0.5)),
            (std::min)(255u, unsigned(b + 0.5)));
    }

    unsigned short Resolve(unsigned index) const
    {
        const unsigned dot = dots->words[index];
        const unsigned kind = dot & 0xff000000u;
        if (kind == Black) return 0;
        if (kind == Ink) return static_cast<unsigned short>(dot);
        if (kind == House || kind == Flash) {
            const auto color = Pack((dot >> 16) & 255u, (dot >> 8) & 255u, dot & 255u);
            return static_cast<unsigned short>(kind == Flash ? ~color : color);
        }
        const auto ground = Ground_Color(index);
        return static_cast<unsigned short>(kind == Fog ? (ground >> 1) & 0x7bef : ground);
    }

    void Replay(unsigned short* dest, int pitch, bool background = false) const
    {
        for (unsigned y = 0; y < dots->height; ++y) {
            for (unsigned x = 0; x < dots->width; ++x) {
                const unsigned i = x + y * dots->width;
                dest[x] = background ? static_cast<unsigned short>(Ground_Color(i)) : Resolve(i);
            }
            dest += pitch;
        }
    }
};

} // namespace YR::Display
