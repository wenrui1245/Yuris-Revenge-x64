// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once
#include "ares_drop.h"

class Cell;
class SuperClass;
class SuperWeaponTypeClass;
class TeamClass;
class RulesClass;

namespace AresDelivery {
// Negative keys address sides, positive keys countries. Zero is the SW default.
struct Plane {
    int Scope, Number, Count, First, Size;
    AircraftTypeClass const *Aircraft;
    bool operator==(Plane const &) const = default;
};
struct Config {
    TypeList<Plane> Planes;
    AresDrop::Units Payload, Pods, Delivery;
    TypeList<int> Counts;
    AircraftTypeClass const *Spy;
    int Mission, Minimum, Maximum, Owner;
    float Veterancy;
    bool BaseNormal, OwnPods, OwnSpy;
    Config();
    explicit Config(NoInitClass const &x) : Planes(x), Payload(x), Pods(x), Delivery(x), Counts(x) {}
    void Read(CCINIClass &ini, SuperWeaponTypeClass &type);
    void Clear();
    void CRC(CRCEngine &crc) const;
    void Detach(AbstractClass const *target);
    HRESULT Load(IStream *stream);
    HRESULT Save(IStream *stream) const;
    int Number(HouseClass const &owner) const;
    AircraftTypeClass const *Resolve(HouseClass const &owner, int number, bool american, AresDrop::Manifest &cargo) const;
};
bool Launch(SuperClass &sw, Cell const &cell, bool player);
bool Handles(SuperWeaponTypeClass const &type);
int Distance(RulesClass const &rules, int offset, bool friendly);
bool Iron(HouseClass &owner, Cell const &cell, int group);
}
