// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>

namespace FrameCost {
// Set once from the selected rules, before any scenario. The map, player
// preferences and the presence of a log sink do not override this policy.
inline std::atomic<bool> samplingEnabled{true};

inline bool Sampling() noexcept
{
    return samplingEnabled.load(std::memory_order_relaxed);
}
} // namespace FrameCost
