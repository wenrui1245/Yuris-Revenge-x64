// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "layer_mask.h"
#include "world_lifetime.h"
#include <cstdint>
#include <memory>
#include <new>

namespace YR::ECS {
// Positions in FoggedObjectIndex can all change when its next lookup
// sorts an insertion, including several snapshots with the same key.
// Never use pointer identity or an unchanged count as proof of stability.
inline thread_local std::uint64_t fogOrder = 1;
inline void FogRecordsChanged() noexcept { ++fogOrder; }

// A frozen image's world bounds include its attachments. During a normal
// repaint remember only which slots cannot intersect a nearby camera.
// The actual clip, CanDraw, cell fog and art are still evaluated live.
class FrozenFogView {
    static constexpr int Margin = 128;
    static constexpr int DamageMargin = 32;
    struct Area {
        std::int64_t left, top, right, bottom;
        bool Covers(Area other) const noexcept
        {
            return left <= other.left && top <= other.top &&
                right >= other.right && bottom >= other.bottom;
        }
        bool Misses(Area other) const noexcept
        {
            return other.left > right || other.top > bottom || other.right < left || other.bottom < top;
        }
    };
    LayerMask outside, outsideDamage;
    Area area{}, damage{};
    std::uint64_t world{}, order{};
    int size{};
    bool busy{}, damageValid{};

public:
    class Pass {
        WorldViewIteration walk;
        FrozenFogView* owner{};
        const std::uint64_t start = fogOrder;
        const int total, limit;
        bool reuse{}, useDamage{}, buildDamage{};

    public:
        Pass(FrozenFogView* view, int count, int x, int y, int width, int height) noexcept
            : total(count), limit(count < LayerMask::Capacity ? count : LayerMask::Capacity)
        {
            if (!view || view->busy || count < LayerMask::Bits || width <= 0 || height <= 0) return;
            owner = view;
            view->busy = true;
            const Area window{x, y, std::int64_t(x) + width, std::int64_t(y) + height};
            const auto world = WorldLifetime();
            if (view->world == world && view->order == start && view->size == count &&
                view->area.Covers(window)) {
                reuse = true;
                return;
            }
            view->size = 0;
            view->damageValid = false;
            view->world = world;
            view->order = start;
            view->area = {window.left - Margin, window.top - Margin, window.right + Margin, window.bottom + Margin};
            // Clear only the live words. A missing observation always means
            // "visit", never an assumption about the snapshot's visibility.
            view->outside.Clear(limit);
        }
        ~Pass() { if (owner) owner->busy = false; }
        bool Current() const noexcept { return walk.valid && start == fogOrder; }
        bool Reusing() const noexcept { return reuse; }
        bool ReusingDamage() const noexcept { return useDamage; }

        // Called once, before the first Next. The hull is computed by the
        // existing clip collector. It never changes the clips or paint order.
        void LimitToDamage(std::int64_t x, std::int64_t y, int width, int height) noexcept
        {
            if (!owner || width <= 0 || height <= 0) return;
            const Area requested{x, y, x + width, y + height};
            if (!owner->area.Covers(requested)) return;
            if (reuse && owner->damageValid && owner->damage.Covers(requested)) {
                useDamage = true;
                return;
            }
            owner->damageValid = false;
            owner->damage = {x - DamageMargin, y - DamageMargin,
                requested.right + DamageMargin, requested.bottom + DamageMargin};
            // Warm passes will never observe slots outside the broad view.
            // Inherit just its initialized words, not the invalid tail.
            owner->outsideDamage.CopyPrefix(owner->outside, limit);
            buildDamage = true;
        }

        int Next(int first) const noexcept
        {
            if (!Current()) return total;
            // The uncached tail, if any, follows the original ordered walk.
            if (useDamage) return owner->outsideDamage.Next(first, limit);
            return reuse ? owner->outside.Next(first, limit) : first;
        }

        void Observe(int slot, int x, int y, int width, int height) noexcept
        {
            if (!owner || (reuse && !buildDamage) || unsigned(slot) >= unsigned(limit) || width <= 0 || height <= 0) return;
            const Area bounds{x, y, std::int64_t(x) + width, std::int64_t(y) + height};
            if (!reuse && owner->area.Misses(bounds)) owner->outside.Exclude(slot);
            if (buildDamage && owner->damage.Misses(bounds)) owner->outsideDamage.Exclude(slot);
        }

        void Complete() noexcept
        {
            if (!owner || !Current() || owner->world != WorldLifetime()) return;
            if (!reuse) owner->size = total;
            if (buildDamage) owner->damageValid = true;
        }
    };
};

inline thread_local std::unique_ptr<FrozenFogView> frozenFog;
inline FrozenFogView* OpenFrozenFog(int count) noexcept
{
    if (count < LayerMask::Bits) return nullptr;
    if (!frozenFog) frozenFog.reset(new (std::nothrow) FrozenFogView);
    return frozenFog.get();
}
} // namespace YR::ECS
