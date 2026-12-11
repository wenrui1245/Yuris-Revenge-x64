// SPDX-License-Identifier: GPL-3.0-or-later
#include "fastmath.h"

#include <cstdint>
#include <cstdio>

extern "C" {
extern float sin_tab[10244];
extern float asin_tab[4100];
extern float tan_tab[4100];
extern float atan_tab[4098];
extern int sqrt_tab[16386];
}

namespace {

template<class T, std::size_t N>
std::uint64_t TableHash(const T (&table)[N])
{
    static_assert(sizeof(T) == 4);
    auto bytes = reinterpret_cast<const unsigned char*>(table);
    std::uint64_t result = UINT64_C(14695981039346656037);
    for (std::size_t i = 0; i < sizeof(table); ++i) {
        result = (result ^ bytes[i]) * UINT64_C(1099511628211);
    }
    return result;
}

bool Near(float actual, float expected, float tolerance = 0.001f)
{
    return std::isfinite(actual) && std::fabs(actual - expected) <= tolerance;
}

} // namespace

int main()
{
    static_assert(sizeof(void*) == 8);
    // FNV-1a of the original DWORD data in little-endian order, including its
    // padding. These constants also catch accidental float re-generation.
    if (TableHash(sin_tab) != UINT64_C(0xd245c3c801a23577)
        || TableHash(asin_tab) != UINT64_C(0xf4260085db318871)
        || TableHash(tan_tab) != UINT64_C(0xf754386bb97bd117)
        || TableHash(atan_tab) != UINT64_C(0xb1a2fb12338b2fd9)
        || TableHash(sqrt_tab) != UINT64_C(0xdb527423bfcb5269)) {
        std::fputs("Native fastmath table bytes differ from the source data.\n", stderr);
        return 1;
    }

    constexpr float pi = 3.14159265358979323846f;
    if (!Near(fastmath::sinf(0), 0) || !Near(fastmath::cosf(0), 1)
        || !Near(fastmath::sinf(pi / 2), 1) || !Near(fastmath::sinf(-pi / 2), -1)
        || !Near(fastmath::cosf(-pi), -1) || !Near(fastmath::cosf(2 * pi), 1)
        || !Near(fastmath::tanf(0), 0) || !Near(fastmath::tanf(pi / 4), 1)
        || !Near(fastmath::asinf(-1), -pi / 2) || !Near(fastmath::asinf(1), pi / 2)
        || !Near(fastmath::asinf(0), 0) || !Near(fastmath::acosf(1), 0)
        || !Near(fastmath::atan2f(0, 0), 0) || !Near(fastmath::atan2f(1, 0), pi / 2)
        || !Near(fastmath::atan2f(-1, 0), -pi / 2)
        || !Near(fastmath::atan2f(1, 1), pi / 4, 0.02f)
        || !Near(fastmath::atan2f(1, -1), 3 * pi / 4, 0.02f)
        || !Near(fastmath::atan2f(-1, -1), -3 * pi / 4, 0.02f)
        || !Near(fastmath::atan2f(-1, 1), -pi / 4, 0.02f)
        || !Near(fastmath::atan2f(1, 1e-20f), pi / 2)
        || !Near(fastmath::atan2f(-1, -1e-20f), -pi / 2)
        || !Near(fastmath::sqrtf(0), 0) || !Near(fastmath::sqrtf(1), 1)
        || !Near(fastmath::sqrtf(4), 2) || !Near(fastmath::sqrtf(2), std::sqrt(2.0f))) {
        std::fputs("Native fastmath function boundary checks failed.\n", stderr);
        return 1;
    }
    std::puts("x64 fastmath: all table bytes and real math boundary checks passed.");
    return 0;
}
