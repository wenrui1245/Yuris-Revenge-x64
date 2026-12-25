// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "game/debug_log.h"

namespace YR::Score {
template<class Record>
void Log(const Record& record, const char* result)
{
    if (!DebugLog::enabled) return;
    char name[128]{};
    WideCharToMultiByte(CP_UTF8, 0, record.Name, -1, name, sizeof name, nullptr, nullptr);
    DebugLog::Write("score name=%s result=%s scheme=%d lost=%d kills=%d built=%d score=%d",
        name, result, int(record.Scheme), record.Lost[0], record.Kills[0], record.Built[0], record.Score[0]);
}
}
