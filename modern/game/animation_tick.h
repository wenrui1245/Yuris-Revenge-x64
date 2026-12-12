// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once
namespace YR::Game {
inline bool Walk_Frame_Due(int frame, int rate)
{
    // A zero rate disables the walk tick, as it does for the idle tick.
    return rate != 0 && (rate == -1 || frame % rate == 0);
}
}
