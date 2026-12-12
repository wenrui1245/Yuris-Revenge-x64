// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "gpu_path_trace.h"

namespace YR::Display {

// Only count work during an active tactical frame. Pixels are the clipped
// area visited, including keyed pixels. No per-operation logging or timers.
struct SurfaceWork {
    struct Counter {
        std::size_t calls{}, pixels{};
        void Add(int width, int height) noexcept
        {
            ++calls;
            pixels += std::size_t(width) * height;
        }
        void Report(const char* path) const noexcept
        {
            if (calls) Trace_Gpu_Path("surface_cpu", path, calls, pixels);
        }
    };
    Counter lock, blit, scale, fill, blend, visibleCopy;

    void Report() const noexcept
    {
        lock.Report("unbounded_lock");
        blit.Report("bit_blit");
        scale.Report("scale");
        fill.Report("fill");
        blend.Report("blend");
        visibleCopy.Report("tracked_copy");
    }
};

inline constinit thread_local SurfaceWork* surfaceWork = nullptr;

} // namespace YR::Display
