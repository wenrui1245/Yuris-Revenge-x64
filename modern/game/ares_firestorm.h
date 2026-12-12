// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

class HouseClass;
class SuperClass;
class BuildingClass;
class FootClass;
class Coord;
class Cell;

namespace AresFirestorm {
extern unsigned ActiveCount;
void Clear();
void Forget(HouseClass const* owner);
void Restore(HouseClass const* owner);
void Click(SuperClass& sw);
void Stop(SuperClass& sw);
int Duration(SuperClass const& sw);
void Drain(HouseClass& owner, int damage);
void Offline(BuildingClass const& provider);
void Links(Cell cell, BuildingClass* wall);
void Idle(BuildingClass& wall);
bool Contact(FootClass& foot);
bool Enter(FootClass& foot, BuildingClass& wall);
void Burn(Cell cell, BuildingClass& wall);
Coord Intercept(Coord const& from, Coord const& to, HouseClass const* shooter);
void Impact(Coord const& hit);
}
