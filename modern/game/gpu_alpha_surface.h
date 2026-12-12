// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bsurface.h"
#include "display/gpu_surface_trace.h"
#include "game/gpu_depth_ring.h"
#include "game/gpu_sprite_batch.h"
#include <algorithm>

namespace YR::Display {

// The GPU shroud already starts at 127. Its CPU ring must still be immediately
// readable through any earlier Lock or Get_Buffer_Offset, even after a pan.
class AlphaSurface final : public BSurface {
    static constexpr unsigned PageBytes = DepthRingWrites::PageBytes;
    static constexpr unsigned Limit = DepthRingWrites::Limit;
    static constexpr unsigned short Clear = 127;

    AlphaSurface(int width, int height, void* storage)
        : BSurface(width, height, sizeof(Clear), storage), watched(storage) {}

    void* const watched;
    bool armed = false;

public:
    static BSurface* Create(int width, int height, unsigned bytes)
    {
        // Use the same bound as the depth ring. Never track small surfaces.
        if (bytes < 4 * Limit * PageBytes) return new BSurface(width, height, sizeof(Clear));
        // A null allocation selects BSurface's ordinary owned buffer.
        return new AlphaSurface(width, height,
            VirtualAlloc(nullptr, bytes, MEM_RESERVE | MEM_COMMIT | MEM_WRITE_WATCH, PAGE_READWRITE));
    }

    ~AlphaSurface() override
    {
        if (watched) VirtualFree(watched, 0, MEM_RELEASE);
    }

    using BSurface::Fill_Rect;
    bool Fill_Rect(const Rect& area, int color) override
    {
        if (!watched || color != Clear || area != Get_Rect()) return BSurface::Fill_Rect(area, color);
        const unsigned bytes = Buff.Get_Size();
        if (armed) {
            const SpriteAccessScope access(this, area);
            void* pages[Limit + 1];
            ULONG_PTR count = Limit + 1;
            DWORD granularity;
            // One non-destructive query per full clear. A spare slot detects
            // truncation. Write only reported pages, including a short tail.
            if (!GetWriteWatch(0, watched, bytes, pages, &count, &granularity) &&
                count <= Limit && granularity == PageBytes) {
                if (!count) return true;
                const auto* end = static_cast<unsigned short*>(watched) + bytes / sizeof(Clear);
                for (unsigned i = 0; i < count; ++i) {
                    auto* start = static_cast<unsigned short*>(pages[i]);
                    const auto words = (std::min)(std::size_t(end - start), PageBytes / sizeof(Clear));
                    std::fill_n(start, words, Clear);
                    if (surfaceWork) surfaceWork->fill.Add(int(words), 1);
                }
                armed = ResetWriteWatch(watched, bytes) == 0;
                return true;
            }
        }
        // Initialization, a dense restore or a failed query must establish a
        // fresh uniform baseline before any pages may be skipped again.
        const bool ok = BSurface::Fill_Rect(area, color);
        armed = ok && ResetWriteWatch(watched, bytes) == 0;
        return ok;
    }
};

} // namespace YR::Display
