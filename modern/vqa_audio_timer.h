// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>
#include <mmsystem.h>

inline UINT Start_VQA_Audio_Timer(UINT period, LPTIMECALLBACK callback, void* context)
{
    if (timeBeginPeriod(period) != TIMERR_NOERROR) {
        return 0;
    }

    const UINT timer = timeSetEvent(period, 1, callback, reinterpret_cast<DWORD_PTR>(context),
        TIME_PERIODIC | TIME_KILL_SYNCHRONOUS);
    if (!timer) {
        timeEndPeriod(period);
    }
    return timer;
}

inline void Stop_VQA_Audio_Timer(UINT timer, UINT period)
{
    if (timer) {
        timeKillEvent(timer);
        timeEndPeriod(period);
    }
}
