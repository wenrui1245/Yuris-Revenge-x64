// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace CpuClock {

unsigned int Split_Counter(std::uint64_t value, unsigned int& high);
int Estimate_MHz(std::uint64_t cycles, std::int64_t elapsedTicks, std::int64_t ticksPerSecond);

} // namespace CpuClock
