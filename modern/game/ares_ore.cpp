// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "always.h"
#include "geometry.h"
#include "ares_ore.h"
#include "_rules.h"
#include "rules.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "scenario.h"
#include "unit.h"
#include "unittype.h"
#include "tiberium.h"
#include "_map.h"
#include "map.h"
#include "cell.h"
#include "sun.h"
#include "overtype.h"
#include "ccrand.h"
#include <climits>
#include <cmath>

namespace AresOre {
int Frames(double minutes)
{
    const double frames = minutes * TICKS_PER_MINUTE;
    if (!std::isfinite(frames) || frames < 1) return 1;
    return frames >= INT_MAX ? INT_MAX : int(frames + 0.5);
}

int Damage(TiberiumClass const &resource)
{
    if (resource.ContactDamage >= 0) return resource.ContactDamage;
    return resource.Power >= 10 ? resource.Power / 10 : 1;
}

int HealAmount(TechnoClass const &object, TiberiumClass const &resource, int frame)
{
    const int delay = resource.HealFrames > 0 ? resource.HealFrames : Rule->OreHealFrames;
    if (delay <= 0 || frame % delay || object.Strength <= 0) return 0;
    const int limit = object.Techno_Type_Class()->MaxStrength;
    if (object.Strength >= limit) return 0;
    int step;
    switch (object.Fetch_RTTI()) {
        case RTTI_INFANTRY: step = resource.HealIStep >= 0 ? resource.HealIStep : Rule->IRepairStep; break;
        case RTTI_UNIT: step = resource.HealUStep >= 0 ? resource.HealUStep : Rule->URepairStep; break;
        case RTTI_AIRCRAFT: step = resource.HealStep >= 0 ? resource.HealStep : Rule->RepairStep; break;
        default: return 0;
    }
    if (step <= 0) return 0;
    return step < limit - object.Strength ? step : limit - object.Strength;
}

bool LeavesRemains(TechnoTypeClass const &type)
{
    return type.TiberiumRemains < 0 ? Rule->TiberiumHealEnabled && type.IsTiberiumHeal : type.TiberiumRemains != 0;
}

static bool Spawn(UnitTypeClass const &type, HouseClass &house, Cell cell)
{
    auto *child = new UnitClass(&type, &house);
    if (!child) return false;
    ++ScenarioInit;
    const bool placed = child->Unlimbo(Map[cell].Center_Coord(), DIR_N);
    --ScenarioInit;
    if (!placed) delete child;
    return placed;
}

static void Transform(Cell cell, int chance)
{
    if (chance <= 0 || !Rule->SmallVisceroid || !Scen->IsTiberiumDeathToVisceroid) return;
    if (chance < 100 && Random_Pick(0, 99) >= chance) return;
    const int country = HouseTypeClass::From_Name("Neutral");
    if (country < 0) return;
    if (auto *neutral = HouseClass::FindByCountryIndex(country))
        Spawn(*Rule->SmallVisceroid, *neutral, cell);
}

bool Tick(FootClass &object)
{
    // Some locomotors do not issue PCP_END. Compare the actual map cell once
    // per movement tick and remember even airborne or immune crossings.
    const Cell cell = object.Get_Cell();
    const bool entered = Rule->TiberiumDamageEnabled &&
        (cell.X != object.LastOreX || cell.Y != object.LastOreY);
    if (entered) {
        object.LastOreX = cell.X;
        object.LastOreY = cell.Y;
    }
    if ((!entered && !Rule->TiberiumHealEnabled) || object.Strength <= 0 || object.IsOnBridge ||
        object.IsSinking || object.IsCrashing || object.Transporter) return false;
    auto &type = *object.Techno_Type_Class();
    const bool harm = entered && !type.IsTiberiumProof && !object.Has_Ability(ABILITY_TIBERIUM_PROOF);
    const bool heal = Rule->TiberiumHealEnabled && (harm || object.Strength < type.MaxStrength) &&
        (type.IsTiberiumHeal || object.Has_Ability(ABILITY_TIBERIUM_HEAL));
    if ((!harm && !heal) || object.IsBeingWarpedOut() || object.IsWarpingIn()) return false;
    if (unsigned(cell.X) >= MAP_CELL_W || unsigned(cell.Y) >= MAP_CELL_H ||
        cell.X + cell.Y * MAP_CELL_W >= Map.Array.Length()) return false;
    auto &tile = Map[cell];
    if (&tile == &InvalidCell || tile.Overlay < 0 || tile.Overlay >= OverlayTypes.Count() ||
        !OverlayTypes[tile.Overlay]) return false;
    const int id = tile.Tiberium_Type_Here();
    if (id < 0 || id >= Tiberiums.Count() || !Tiberiums[id]) return false;
    const int height = object.Get_Height_AGL();
    if (height < 0 || height > Rule->HoverHeight) return false;
    auto &resource = *Tiberiums[id];
    if (harm) {
        int amount = Damage(resource);
        auto *warhead = resource.ContactWarhead ? resource.ContactWarhead : Rule->C4Warhead;
        if (amount > 0 && warhead) {
            const int chance = type.TiberiumTransmogrify < 0 ? Rule->TiberiumTransmogrify : type.TiberiumTransmogrify;
            if (object.Take_Damage(amount, 0, warhead, nullptr, false, true) == RESULT_DESTROYED) {
                Transform(cell, chance);
                return true;
            }
            if (!object.IsActive || object.IsInLimbo || object.Strength <= 0) return true;
        }
    }
    if (heal) object.Strength += HealAmount(object, resource, Frame);
    return false;
}

void Scatter(TechnoClass &object)
{
    if (object.IsInLimbo || !Tiberiums.Count() || !Tiberiums[0] || !Tiberiums[0]->Overlay ||
        !Map.In_Local_Radar(object.PositionCoord)) return;
    auto &center = Map[object.PositionCoord];
    int left = 5;
    const int start = Random_Pick(0, 7);
    for (int i = 0; i < 8 && left; ++i) {
        auto &neighbor = center.Adjacent_Cell(static_cast<FacingType>((start + i) % 8));
        if (&neighbor == &InvalidCell) continue;
        int count = Random_Pick(0, 2);
        if (count > left) count = left;
        if (count && neighbor.Place_Tiberium(static_cast<TiberiumType>(0), count)) left -= count;
    }
}

bool Merge(UnitClass &object)
{
    if (ScenarioInit || !object.IsActive || object.IsInLimbo || object.IsOnBridge || object.Strength <= 0) return false;
    const Cell cell = object.Get_Cell();
    auto *other = Map[cell].Cell_Techno(Point2D(0, 0), false, &object);
    if (!other || other->Fetch_RTTI() != RTTI_UNIT || !static_cast<UnitClass *>(other)->Class->SmallVisceroid ||
        !other->IsActive || other->IsInLimbo || other->Strength <= 0 || other->Get_Cell() != cell) return false;
    if (!Spawn(*Rule->LargeVisceroid, *object.House, cell)) return false;
    other->Delete_Me();
    object.Delete_Me();
    return true;
}
}
