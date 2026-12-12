// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once
#include "typelist.h"

class CCINIClass;
class CRCEngine;
class TechnoTypeClass;
class BuildingTypeClass;
class HouseTypeClass;
class BuildingClass;
class RulesClass;
class HouseClass;

namespace AresRequirements {
struct Group {
    char Name[64];
    int Start, Count;
    bool OverrideBuildings, OverrideAlternates;
    bool operator==(const Group &) const = default;
};
struct Config {
    TypeList<int> Negative, Alternatives;
    unsigned Theaters, Stolen, Owners, Forbidden, SpyTech;
    bool AllPlans, Permanent, CustomSpy;
    bool ReverseVictims, Reversible, UndoReverse;
    TechnoTypeClass const *ReversedAs;
    Config() : Theaters(~0u), Stolen(0), Owners(0), Forbidden(0), SpyTech(0),
        AllPlans(false), Permanent(false), CustomSpy(false),
        ReverseVictims(false), Reversible(true), UndoReverse(false), ReversedAs(nullptr) {}
    explicit Config(NoInitClass const &x) : Negative(x), Alternatives(x) {}
    void Read(CCINIClass const &ini, TechnoTypeClass &type);
    void CRC(CRCEngine &crc) const;
};

struct Provider {
    int Country = -1;
    bool All = false;
    bool operator==(const Provider &) const = default;
};
struct OwnerPlans {
    unsigned Sources[9][32]{};
    unsigned Masks[9]{};
    void Adjust(Provider source, int slot, bool add);
    unsigned Countries(int slot) const { return Masks[slot] | Masks[8]; }
};
unsigned NativePlans(HouseTypeClass const *country);
bool Reversed(HouseClass const &owner, TechnoTypeClass const &type);
bool Reverse(BuildingClass const &building, TechnoTypeClass const &victim);
void Undo(HouseClass &owner);
Provider Source(BuildingClass const &building, int slot);
void Capture(BuildingClass const &building, HouseClass &owner);
void ReadGroups(RulesClass &rules, CCINIClass const &ini);
bool Allowed(HouseClass const &owner, TechnoTypeClass const &type);
bool FactoryAllowed(HouseClass const &owner, TechnoTypeClass const &type);
bool Owns(HouseClass const &owner, int value);
bool Satisfied(HouseClass const &owner, TechnoTypeClass const &type,
    DynamicVectorClass<BuildingTypeClass const *> const *planned = nullptr, int count = 0);
}
