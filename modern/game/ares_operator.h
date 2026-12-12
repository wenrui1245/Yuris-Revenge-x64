// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

class TechnoClass;
class UnitClass;
class InfantryClass;
class WarheadTypeClass;
class HouseClass;

namespace AresOperator {
bool Operated(TechnoClass const &object);
void Update(UnitClass &unit);
int Brightness(UnitClass const &unit, int value);
TechnoClass *Nearest(InfantryClass const &driver);
bool TakeVehicle(InfantryClass &driver);
void Curtain(TechnoClass &object, WarheadTypeClass const &wh, HouseClass *attacker);
}
