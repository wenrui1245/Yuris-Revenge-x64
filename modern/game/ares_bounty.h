// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

class RulesClass;
class CCINIClass;
class TechnoClass;
class Tactical;

namespace AresBounty {
void Read(RulesClass &rules, CCINIClass const &ini);
void Award(TechnoClass &victim, TechnoClass const &killer);
void Draw(Tactical &view);
void Clear();
}
