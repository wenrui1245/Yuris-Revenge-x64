// SPDX-License-Identifier: GPL-3.0-or-later
#include "cpu_clock.h"
#include "mpu.h"

#include <cstdint>
#include <cstdio>
#include <intrin.h>
#include <limits>
#include <stdexcept>
#include <windows.h>

namespace {

void Require(bool condition, const char* failure)
{
    if (!condition) throw std::runtime_error(failure);
}

std::uint64_t Combine_Counter(unsigned int low, unsigned int high)
{
    return (static_cast<std::uint64_t>(high) << 32) | low;
}

void Check_Arithmetic()
{
    unsigned int high = 0;
    Require(CpuClock::Split_Counter(0xffffffff, high) == 0xffffffff && high == 0,
        "preserve the low half immediately before it wraps");
    Require(CpuClock::Split_Counter(0x100000000, high) == 0 && high == 1,
        "carry the low-half wrap into the upper 32 bits");
    Require(CpuClock::Split_Counter(0xf1234567abcdef01, high) == 0xabcdef01 && high == 0xf1234567,
        "preserve both halves without signed truncation");

    Require(CpuClock::Estimate_MHz(2'399'500, 10'000, 10'000'000) == 2400,
        "round the timestamp rate to the nearest MHz");
    Require(CpuClock::Estimate_MHz(9'000'000'000, 30'000'000, 10'000'000) == 3000,
        "estimate a rate from differences greater than 32 bits");
    Require(CpuClock::Estimate_MHz(1000, 0, 10'000'000) == 0
            && CpuClock::Estimate_MHz(1000, -1, 10'000'000) == 0
            && CpuClock::Estimate_MHz(1000, 10, 0) == 0
            && CpuClock::Estimate_MHz((std::numeric_limits<std::uint64_t>::max)(), 1, 10'000'000) == 0,
        "reject invalid and out-of-range samples");
}

void Check_Windows_Clock()
{
    LARGE_INTEGER frequency{}, before{}, after{};
    Require(QueryPerformanceFrequency(&frequency) && frequency.QuadPart > 0, "read the Windows QPC rate");
    unsigned int high = 0;
    auto low = Get_CPU_Rate(high);
    Require(Combine_Counter(low, high) == static_cast<std::uint64_t>(frequency.QuadPart),
        "return ticks per second for the same clock");

    Require(QueryPerformanceCounter(&before), "read the QPC lower bound");
    low = Get_CPU_Clock(high);
    Require(QueryPerformanceCounter(&after), "read the QPC upper bound");
    const auto counter = Combine_Counter(low, high);
    Require(counter >= static_cast<std::uint64_t>(before.QuadPart)
            && counter <= static_cast<std::uint64_t>(after.QuadPart), "return the full QPC tick count");

    int features[4];
    __cpuid(features, 1);
    const auto rate = Get_RDTSC_CPU_Speed();
    Require((features[3] & (1 << 4)) ? rate > 0 : rate == 0, "measure the timestamp rate when supported");
    Require(Get_RDTSC_CPU_Speed() == rate, "reuse the diagnostic sample");
}

} // namespace

int main()
{
    try {
        Check_Arithmetic();
        Check_Windows_Clock();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
    std::printf("QPC and timestamp checks passed (%d MHz)\n", Get_RDTSC_CPU_Speed());
}
