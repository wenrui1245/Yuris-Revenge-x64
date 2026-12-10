// SPDX-License-Identifier: GPL-3.0-or-later
#include "cpu_clock.h"
#include "mpu.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <emmintrin.h>
#include <limits>
#include <intrin.h>
#include <windows.h>

unsigned int CpuClock::Split_Counter(std::uint64_t value, unsigned int& high)
{
    high = static_cast<unsigned int>(value >> 32);
    return static_cast<unsigned int>(value);
}

int CpuClock::Estimate_MHz(std::uint64_t cycles, std::int64_t elapsedTicks, std::int64_t ticksPerSecond)
{
    if (!cycles || elapsedTicks <= 0 || ticksPerSecond <= 0) return 0;

    const double cyclesPerTick = static_cast<double>(cycles) / static_cast<double>(elapsedTicks);
    const double MHz = std::round(cyclesPerTick * (static_cast<double>(ticksPerSecond) / 1'000'000.0));
    return MHz <= (std::numeric_limits<int>::max)() ? static_cast<int>(MHz) : 0;
}

unsigned int Get_CPU_Rate(unsigned int& high)
{
    LARGE_INTEGER frequency{};
    if (!QueryPerformanceFrequency(&frequency)) frequency.QuadPart = 0;
    return CpuClock::Split_Counter(static_cast<std::uint64_t>(frequency.QuadPart), high);
}

extern "C" unsigned int __cdecl Get_CPU_Clock(unsigned int& high)
{
    LARGE_INTEGER counter{};
    if (!QueryPerformanceCounter(&counter)) counter.QuadPart = 0;
    return CpuClock::Split_Counter(static_cast<std::uint64_t>(counter.QuadPart), high);
}

namespace {

std::uint64_t Read_Timestamp()
{
    _mm_lfence();
    const auto timestamp = __rdtsc();
    _mm_lfence();
    return timestamp;
}

int Sample_Timestamp_Rate()
{
    int features[4];
    __cpuid(features, 1);
    if (!(features[3] & (1 << 4))) return 0;

    LARGE_INTEGER frequency{};
    if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0) return 0;

    std::array<int, 3> samples{};
    std::size_t count = 0;
    for (std::size_t trial = 0; trial < samples.size(); ++trial) {
        LARGE_INTEGER before{}, after{};
        if (!QueryPerformanceCounter(&before)) continue;
        const auto start = Read_Timestamp();
        Sleep(5);
        const auto end = Read_Timestamp();
        if (!QueryPerformanceCounter(&after) || end <= start || after.QuadPart <= before.QuadPart) continue;

        const auto MHz = CpuClock::Estimate_MHz(end - start, after.QuadPart - before.QuadPart, frequency.QuadPart);
        if (MHz > 0) samples[count++] = MHz;
    }
    if (count == 0) return 0;
    std::sort(samples.begin(), samples.begin() + count);
    return samples[count / 2];
}

} // namespace

int Get_RDTSC_CPU_Speed(void)
{
    // On modern x64 hardware TSC usually runs at a fixed reference rate.
    static const int cachedMHz = Sample_Timestamp_Rate();
    return cachedMHz;
}
