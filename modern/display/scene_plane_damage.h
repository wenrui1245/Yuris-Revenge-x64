// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>

namespace YR::Display {

struct ScenePlaneRect {
    unsigned left{};
    unsigned top{};
    unsigned right{};
    unsigned bottom{};

    void Include(ScenePlaneRect r)
    {
        if (r.left >= r.right || r.top >= r.bottom) return;
        if (!right) {
            *this = r;
            return;
        }
        left = (std::min)(left, r.left);
        top = (std::min)(top, r.top);
        right = (std::max)(right, r.right);
        bottom = (std::max)(bottom, r.bottom);
    }

    unsigned Area() const { return (right - left) * (bottom - top); }
    bool operator==(const ScenePlaneRect&) const = default;
};

class ScenePlanePatches;

// Only the intersection survives a pan. The exposed strips keep their
// previous values until the normal difference copy replaces them.
struct ScenePlaneScroll {
    enum : unsigned { Color = 1, Depth = 2, Alpha = 4, All = 7 };
    ScenePlaneRect source;
    unsigned x{}, y{}, planes{};
};

// The bounding box remains sufficient for clients without a patch list.
// Only the publication owns storage, borrowed through the immediate submission.
struct ScenePlaneDamage : ScenePlaneRect {
    constexpr ScenePlaneDamage() = default;
    constexpr ScenePlaneDamage(ScenePlaneRect r) : ScenePlaneRect(r) {}
    constexpr ScenePlaneDamage(unsigned x, unsigned y, unsigned endX, unsigned endY)
        : ScenePlaneRect{x, y, endX, endY} {}
    const ScenePlanePatches* patches{};
};

class ScenePlanePatches {
public:
    void SetSize(unsigned width, unsigned height)
    {
        shiftX = std::bit_width((width - 1) >> 3);
        shiftY = std::bit_width((height - 1) >> 3);
    }

    // Accumulate directly into one of 8x8 spatial buckets. A wide span stays
    // intact. No allocation or search, even across multiple skipped presents.
    void Add(ScenePlaneDamage& damage, ScenePlaneRect r)
    {
        if (!damage.right) {
            active = 0;
            area = 0;
            damage.patches = this;
        }
        damage.Include(r);
        if (damage.patches != this) return; // An untracked write already requires the entire box.
        const unsigned slot = ((r.left >> shiftX) & 7) + (((r.top >> shiftY) & 7) << 3);
        const auto bit = std::uint64_t{1} << slot;
        auto& box = boxes[slot];
        if (active & bit) {
            area -= box.Area();
            box.Include(r);
        } else {
            active |= bit;
            box = r;
        }
        area += box.Area();
        bounds = damage;
    }

    // Only visit changed buckets when they transfer fewer pixels. Adjacent
    // dense rows take one ordinary box, with no bucket walk on that path.
    template<class Submit>
    bool SubmitSparse(ScenePlaneRect damage, Submit submit) const
    {
        if (bounds != damage || area >= damage.Area()) return false;
        for (auto bits = active; bits; bits &= bits - 1) {
            auto index = std::countr_zero(bits);
            auto box = boxes[index];
            // A vertical strip exposed by scrolling often spans every band.
            // Consume each contiguous successor here instead of issuing more uploads.
            while (index < 56 && (bits & (std::uint64_t{1} << (index + 8)))) {
                const auto& next = boxes[index + 8];
                if (next.left != box.left || next.right != box.right || next.top != box.bottom) break;
                index += 8;
                box.bottom = next.bottom;
                bits &= ~(std::uint64_t{1} << index);
            }
            submit(box);
        }
        return true;
    }

private:
    ScenePlaneRect boxes[64]{};
    ScenePlaneRect bounds{};
    std::uint64_t active{};
    std::uint64_t area{};
    unsigned shiftX{}, shiftY{};
};

} // namespace YR::Display
