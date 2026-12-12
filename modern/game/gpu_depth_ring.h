// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "zbuffer.h"
#include <cstddef>
#include <emmintrin.h>

namespace YR::Display {

// Stop at the first mixed cache line. A short result means that normal
// damage handling is required, not that the next sample is necessarily near.
inline std::size_t Clear_Depth_Prefix(const unsigned short* pixels, std::size_t count)
{
    const auto ones = _mm_set1_epi16(-1);
    std::size_t i = 0;
    for (; count - i >= 32; i += 32) {
        const auto* p = reinterpret_cast<const __m128i*>(pixels + i);
        const auto a = _mm_and_si128(_mm_loadu_si128(p), _mm_loadu_si128(p + 1));
        const auto b = _mm_and_si128(_mm_loadu_si128(p + 2), _mm_loadu_si128(p + 3));
        if (_mm_movemask_epi8(_mm_cmpeq_epi16(_mm_and_si128(a, b), ones)) != 0xffff) return i;
    }
    while (i < count && pixels[i] == 0xffffu) ++i;
    return i;
}

// A successful read covers ALL possible CPU writes since a proven far plane,
// including those through pointers borrowed before that clear. No ring pointer
// escapes this synchronous operation. A full list is never treated as complete.
class DepthRingWrites {
public:
    static constexpr unsigned Limit = 16;
    static constexpr unsigned PageBytes = 4096;
    bool Read(const ZBuffer& ring);
    // Only after a successful clear or a complete proof on the game thread.
    static void Reset_Far(const ZBuffer& ring);

    bool Empty() const { return !count; }

    // One physical page can straddle the logical seam. Visit each of its
    // samples at most once, clipping the last page to the actual allocation.
    template<class Visit>
    void Spans(const ZBuffer& ring, RasterBufferAddress origin, Visit visit) const
    {
        const unsigned size = ring.Get_Buffer_Width() * ring.Get_Buffer_Height();
        constexpr unsigned pageWords = PageBytes / sizeof(unsigned short);
        const auto end = ring.Get_Buffer_End();
        const unsigned tail = unsigned((end - origin) / sizeof(unsigned short));
        for (unsigned i = 0; i < count; ++i) {
            auto* data = static_cast<unsigned short*>(pages[i]);
            const auto address = reinterpret_cast<RasterBufferAddress>(data);
            const unsigned left = unsigned((end - address) / sizeof(*data));
            const unsigned length = left < pageWords ? left : pageWords;
            const unsigned start = (left > tail ? size : 0) + tail - left;
            const unsigned first = length < size - start ? length : size - start;
            visit(data, start, first);
            if (length > first) visit(data + first, 0, length - first);
        }
    }

private:
    void* pages[Limit + 1];
    unsigned count{};
};

} // namespace YR::Display
