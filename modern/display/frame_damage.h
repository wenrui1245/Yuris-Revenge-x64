// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>
#include <atomic>
#include <cstdint>

namespace YR::Display {

// Logical RGB565 pixels. Zero is a redraw, all ones means unknown damage.
// A D3D11 surface fits four 16-bit edges. A single exchange consumes all
// pending invalidations without losing a concurrent mouse or paint update.
struct FrameDamage {
    std::uint64_t edges = 0;
    static constexpr FrameDamage Full() { return {UINT64_MAX}; }
    static constexpr FrameDamage Region(RECT r)
    {
        if (r.left < 0 || r.top < 0 || r.right <= r.left || r.bottom <= r.top ||
            r.right > 65535 || r.bottom > 65535) return Full();
        return {std::uint64_t(r.left) | std::uint64_t(r.top) << 16 |
            std::uint64_t(r.right) << 32 | std::uint64_t(r.bottom) << 48};
    }
    constexpr RECT Area() const
    {
        return {LONG(edges & 65535), LONG(edges >> 16 & 65535),
            LONG(edges >> 32 & 65535), LONG(edges >> 48)};
    }
    constexpr FrameDamage With(FrameDamage update) const
    {
        if (!edges || update.edges == UINT64_MAX) return update;
        if (!update.edges || edges == UINT64_MAX) return *this;
        const auto a = Area(), b = update.Area();
        return Region({a.left < b.left ? a.left : b.left, a.top < b.top ? a.top : b.top,
            a.right > b.right ? a.right : b.right, a.bottom > b.bottom ? a.bottom : b.bottom});
    }
};

class PendingFrameDamage {
public:
    void Invalidate() noexcept { pending.store(UINT64_MAX, std::memory_order_relaxed); }
    void Add(RECT area) noexcept
    {
        const auto update = FrameDamage::Region(area);
        auto before = pending.load(std::memory_order_relaxed);
        while (!pending.compare_exchange_weak(before, FrameDamage{before}.With(update).edges,
            std::memory_order_relaxed)) {}
    }
    FrameDamage Take() noexcept { return {pending.exchange(0, std::memory_order_relaxed)}; }
private:
    std::atomic<std::uint64_t> pending{UINT64_MAX};
};

} // namespace YR::Display
