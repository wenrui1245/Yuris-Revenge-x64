// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdio>
#include <initializer_list>
#include <xmmintrin.h>

extern "C" {
int FPU_FLAG = 0;
void set_control_word();
unsigned short Read_X87_Control();
void Write_X87_Control(unsigned short value);
}

int main()
{
    const auto original = Read_X87_Control();
    const auto mxcsr = _mm_getcsr();
    bool passed = true;
    // Exercise every rounding mode and every defined x87 precision mode.
    // Keep exceptions masked while changing precision/rounding in this test.
    for (unsigned precision : {0u, 2u, 3u}) {
        for (unsigned rounding = 0; rounding != 4; ++rounding) {
            const auto requested = static_cast<unsigned short>(
                (original & ~0x0f00u) | 0x003fu | (precision << 8) | (rounding << 10));
            Write_X87_Control(requested);
            const auto expected = Read_X87_Control();
            FPU_FLAG = -1;
            set_control_word();
            if (expected != requested || FPU_FLAG != static_cast<int>(expected) ||
                Read_X87_Control() != expected || _mm_getcsr() != mxcsr) {
                std::fprintf(stderr, "Control-word snapshot mismatch: precision=%u rounding=%u\n",
                             precision, rounding);
                passed = false;
            }
        }
    }
    Write_X87_Control(original);
    if (Read_X87_Control() != original) return 1;
    if (!passed) return 1;
    std::puts("x87 control word: 12 snapshots matched; x87 and SSE state preserved");
    return 0;
}
