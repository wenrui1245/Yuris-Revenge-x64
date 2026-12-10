// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

struct IStream;

namespace NativeSave {

void BeginScenarioLoad(int gameType);
bool ReadScenario(IStream *stream);
void FinishScenarioLoad();

}
