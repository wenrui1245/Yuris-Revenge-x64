// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>
#include <atomic>
#include <cstdint>

namespace YR::Display {

// Logical RGB565 pixels. Zero is a redraw, all ones means unknown damage.
// A D3D11 rectangle fits four 16-bit edges. Keep a second rectangle for
// independent writes such as a button strip and the main animation panel.
struct FrameDamage {
    std::uint64_t edges = 0;
    std::uint64_t second = 0;
    static constexpr FrameDamage Full() { return {UINT64_MAX}; }
    // A completed menu copy can have no pixel changes and still supersede
    // a loading page. Keep this distinct from a cursor-only paint.
    static constexpr FrameDamage Unchanged_Copy() { return {0, UINT64_MAX}; }
    constexpr bool Has_Update() const { return edges || second; }
    // A nonempty first slot and an otherwise impossible second rectangle
    // certify an all-zero copy of exactly this extent.
    static constexpr FrameDamage Black(LONG width, LONG height)
    {
        const auto frame = Region({0, 0, width, height});
        return frame.edges == UINT64_MAX ? Full() : FrameDamage{frame.edges, UINT64_MAX};
    }
    constexpr bool Is_Black() const { return edges && second == UINT64_MAX; }
    static constexpr FrameDamage Region(RECT r)
    {
        if (r.left < 0 || r.top < 0 || r.right <= r.left || r.bottom <= r.top ||
            r.right > 65535 || r.bottom > 65535) return Full();
        return {std::uint64_t(r.left) | std::uint64_t(r.top) << 16 |
            std::uint64_t(r.right) << 32 | std::uint64_t(r.bottom) << 48};
    }
    constexpr RECT First() const
    {
        return {LONG(edges & 65535), LONG(edges >> 16 & 65535),
            LONG(edges >> 32 & 65535), LONG(edges >> 48)};
    }
    constexpr RECT Area() const
    {
        return second && second != UINT64_MAX ? Bounds(First(), FrameDamage{second}.First()) : First();
    }
    constexpr std::uint64_t Region_Pixels() const
    {
        return Pixels(First()) + (second && second != UINT64_MAX ? Pixels(FrameDamage{second}.First()) : 0);
    }
    constexpr FrameDamage With(FrameDamage update) const
    {
        if (!update.Has_Update()) return *this;
        if (!edges || update.edges == UINT64_MAX) return update;
        if (!update.edges || edges == UINT64_MAX) return *this;
        // A pending write and a clear can race. Never extend a proof to
        // pixels that could have been overwritten by another producer.
        if (Is_Black() || update.Is_Black()) return Full();
        auto merged = Append(update.First());
        return update.second ? merged.Append(FrameDamage{update.second}.First()) : merged;
    }

private:
    static constexpr RECT Bounds(RECT a, RECT b)
    {
        return {a.left < b.left ? a.left : b.left, a.top < b.top ? a.top : b.top,
            a.right > b.right ? a.right : b.right, a.bottom > b.bottom ? a.bottom : b.bottom};
    }
    static constexpr std::uint64_t Pixels(RECT r)
    {
        return std::uint64_t(r.right - r.left) * (r.bottom - r.top);
    }
    constexpr FrameDamage Append(RECT next) const
    {
        RECT a = First();
        if (second) {
            // On a third write evaluate the three possible merges directly.
            // No growing list or traversal on a delayed presentation.
            const RECT b = FrameDamage{second}.First();
            const auto ab = Bounds(a, b), ac = Bounds(a, next), bc = Bounds(b, next);
            const auto left = Pixels(ac) + Pixels(b), right = Pixels(a) + Pixels(bc);
            if (Pixels(ab) + Pixels(next) <= (left < right ? left : right)) a = ab;
            else if (left < right) { a = ac; next = b; }
            else next = bc;
        }
        const auto box = Bounds(a, next);
        // Pay for a second UpdateSubresource only to save at least 8 KiB.
        if (Pixels(box) < Pixels(a) + Pixels(next) + 4096) return Region(box);
        return {Region(a).edges, Region(next).edges};
    }
};

class PendingFrameDamage {
public:
    void Invalidate() noexcept { Atomic(pending).store(FrameDamage::Full(), std::memory_order_relaxed); }
    void Add(RECT area) noexcept { Merge(FrameDamage::Region(area)); }
    void Merge(FrameDamage update) noexcept
    {
        FrameDamage before{};
        while (!Atomic(pending).compare_exchange_weak(before, before.With(update), std::memory_order_relaxed)) {}
    }
    FrameDamage Take() noexcept { return Atomic(pending).exchange({}, std::memory_order_relaxed); }
private:
    // MSVC x64 atomic_ref uses CMPXCHG16B. Both copies publish and retire
    // together even when the mouse thread invalidates the base concurrently.
    using Atomic = std::atomic_ref<FrameDamage>;
    alignas(Atomic::required_alignment) FrameDamage pending = FrameDamage::Full();
};

// A GPU page covers the RGB565 image without modifying it. Only the
// presentation thread moves damage behind a page or exposes it again.
// Writers (including the mouse thread) still use the atomic pending pair.
class WindowFrameDamage : public PendingFrameDamage {
public:
    void Cover_With_Page() noexcept { covered = covered.With(Take()); }
    FrameDamage Take_For_Paint(bool& pageVisible, bool pageFits) noexcept
    {
        const auto latest = Take();
        if (latest.Has_Update()) pageVisible = false;
        if (pageVisible && pageFits) return {};
        if (!covered.Has_Update()) return latest;
        const auto damage = covered.With(latest);
        covered = {};
        return damage;
    }
    void Reset() noexcept
    {
        covered = {};
        Invalidate();
    }
private:
    FrameDamage covered{};
};

void Request_Menu_Present(FrameDamage damage) noexcept;

} // namespace YR::Display
