// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

class FootClass;
class UnitClass;
class TechnoClass;
class TechnoTypeClass;
class TiberiumClass;

namespace AresOre {
int Frames(double minutes);
int Damage(TiberiumClass const &resource);
int HealAmount(TechnoClass const &object, TiberiumClass const &resource, int frame);
bool LeavesRemains(TechnoTypeClass const &type);
bool Tick(FootClass &object);
bool Merge(UnitClass &object);
void Scatter(TechnoClass &object);
}
