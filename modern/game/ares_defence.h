// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once
#include "ares_factories.h"

class BulletClass;
class BulletTypeClass;
class CellClass;
class InfantryClass;

namespace AresDefence {
struct UnitSettings {
    int Unsellable, AssaulterLevel, StartHeight, Distance;
    unsigned Disable;
    bool HasSpotlight, Turret;
    UnitSettings() : Unsellable(-1), AssaulterLevel(0), StartHeight(430), Distance(1024),
        Disable(0), HasSpotlight(false), Turret(false) {}
    explicit UnitSettings(NoInitClass const &) {}
    void Read(CCINIClass const &ini, char const *section);
    void CRC(CRCEngine &crc) const;
};

struct Rubble {
    int Type, Anim, Owner, Strength;
    bool Remove;
    bool Enabled() const { return Remove || Type >= 0; }
    int Health(int maximum) const;
    void Read(CCINIClass const &ini, char const *section, char const *prefix);
    void CRC(CRCEngine &crc) const;
};

struct Structure {
    AresFactories::Mask Occupiers;
    int UnitSell, EngineerRepairable, GateDown, GateUp, SolidHeight, SolidLevel;
    bool Passable, Raidable;
    float PassThrough, FatalRate, Multiplier;
    char Trench[64];
    Rubble Destroyed, Intact;
    Structure() : UnitSell(-1), EngineerRepairable(-1), GateDown(-2), GateUp(-2),
        SolidHeight(0), SolidLevel(1), Passable(false), Raidable(false),
        PassThrough(0), FatalRate(0), Multiplier(1), Trench{},
        Destroyed{-1,-1,0,0,false}, Intact{-1,-1,0,-1,false} {}
    explicit Structure(NoInitClass const &x) : Occupiers(x) {}
    void Read(CCINIClass const &ini, char const *section);
    void CRC(CRCEngine &crc) const;
};
bool ValidRubble(BuildingTypeClass const &type);
void SyncLight(TechnoClass &unit);
bool Repairable(BuildingTypeClass const &type);
bool CanSell(TechnoClass const &unit, BuildingTypeClass const &pad);
void SyncRaid(BuildingClass &building);
bool Transfer(BuildingClass &from, BuildingClass &to, bool execute);
bool HitOccupant(BulletClass &bullet, BuildingClass &target, int damage, TechnoClass *source, HouseClass *house);
bool Replace(BuildingClass &building, bool repair);
bool Obstacle(CellClass const *source, CellClass const *target, CellClass const *cell, int z,
              BulletTypeClass const *type, HouseClass const *owner);
}
