// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

class InfantryClass;
class TechnoClass;
class TechnoTypeClass;

namespace AresHijack {
enum class Action { None, Drive, Hijack };

bool RequiresOperator(TechnoTypeClass const &vehicle);
bool IsOperator(TechnoTypeClass const &vehicle, TechnoTypeClass const &passenger);
Action Query(InfantryClass const &driver, TechnoClass const &vehicle);
// On success driver is either retired or in cargo. Stop processing it this frame.
bool Enter(InfantryClass &driver, TechnoClass &vehicle);
void Clear(TechnoClass &vehicle);
// Consume the hidden record once and report how many ordinary pilots were killed.
int Escape(TechnoClass &vehicle, bool forced, bool select);
}
