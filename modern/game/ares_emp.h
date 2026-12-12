// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

class AnimTypeClass;
class CCINIClass;
class HouseClass;
class TechnoClass;
class TechnoTypeClass;
class WarheadTypeClass;

namespace AresEMP {
int ReadThreshold(CCINIClass const& ini, char const* section, int fallback);
void ReadSparkles(CCINIClass const& ini, char const* section, AnimTypeClass const*& anim, bool& specified);
int Duration(int current, int change, int cap, double modifier);
bool Immune(TechnoTypeClass const& type);
bool Destructive(int frames, int threshold, bool airborne);
// Returns true when EMP itself has already delivered a lethal hit.
bool Apply(TechnoClass& target, WarheadTypeClass const& wh, TechnoClass* source, HouseClass* house);
void Tick(TechnoClass& target);
void Transfer(TechnoClass const& from, TechnoClass& to);
}
