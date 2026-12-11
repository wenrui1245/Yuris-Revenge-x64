// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "always.h"
#include "geometry.h"
#include "building_index.h"
#include "building.h"
#include "builtype.h"
#include "house.h"
#include "globals.h"
#include <array>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace BuildingIndex {
namespace {
struct Record {
    HouseClass* Owner = nullptr;
    std::array<int, BUILDING_UPGRADE_MAX> Upgrades{-1, -1, -1};
    int FactorySlot = -1;
    std::uint64_t Token = 0;
};
struct OwnerState {
    std::vector<unsigned> Upgrades;
    std::array<std::map<std::uint64_t, BuildingClass*>, 8> Factories;
    std::unordered_set<BuildingClass const*> Buildings;
};
struct Index {
    std::unordered_map<BuildingClass const*, Record> Buildings;
    std::unordered_map<HouseClass const*, OwnerState> Owners;
    std::uint64_t Sequence = 0;
};
Index& State() { static Index state; return state; }
int FactorySlot(RTTIType type, bool naval)
{
    int slot;
    switch (type) {
    case RTTI_UNITTYPE: slot = 0; break;
    case RTTI_INFANTRYTYPE: slot = 2; break;
    case RTTI_AIRCRAFTTYPE: slot = 4; break;
    case RTTI_BUILDINGTYPE: slot = 6; break;
    default: return -1;
    }
    return slot + (naval ? 1 : 0);
}
void Adjust(OwnerState& state, Record const& record, bool add)
{
    // Every installed slot contributes once; the engine has exactly three slots.
    for (int type : record.Upgrades) {
        if (type < 0) continue;
        if (add) {
            if (state.Upgrades.size() <= static_cast<std::size_t>(type)) state.Upgrades.resize(type + 1);
            ++state.Upgrades[type];
        } else if (static_cast<std::size_t>(type) < state.Upgrades.size() && state.Upgrades[type]) {
            --state.Upgrades[type];
        }
        record.Owner->Production_Status_Changed();
    }
}
}

void Remove(BuildingClass const* building)
{
    auto& index = State();
    auto record = index.Buildings.find(building);
    if (record == index.Buildings.end()) return;
    auto owner = index.Owners.find(record->second.Owner);
    if (owner != index.Owners.end()) {
        Adjust(owner->second, record->second, false);
        if (record->second.FactorySlot >= 0) owner->second.Factories[record->second.FactorySlot].erase(record->second.Token);
        owner->second.Buildings.erase(building);
        if (owner->second.Buildings.empty()) index.Owners.erase(owner);
    }
    index.Buildings.erase(record);
}

void Synchronize(BuildingClass* building)
{
    if (!building || !building->Class || !building->House || building->IsInLimbo || !building->IsActive) {
        Remove(building);
        return;
    }
    Record next;
    next.Owner = building->House;
    next.FactorySlot = FactorySlot(building->Class->ToBuild, building->Class->Naval);
    bool upgraded = false;
    // Read only the installed slots when an upgrade or presence event changes them.
    for (int slot = 0; slot < BUILDING_UPGRADE_MAX && slot < building->UpgradeLevel; ++slot) {
        if (auto* type = building->Upgrades[slot]) {
            const int id = type->Fetch_Heap_ID();
            if (id >= 0 && id < BuildingTypes.Count()) { next.Upgrades[slot] = id; upgraded = true; }
        }
    }
    if (next.FactorySlot < 0 && !upgraded) { Remove(building); return; }
    auto& index = State();
    auto previous = index.Buildings.find(building);
    if (previous != index.Buildings.end() && previous->second.Owner == next.Owner &&
        previous->second.FactorySlot == next.FactorySlot) {
        if (previous->second.Upgrades == next.Upgrades) return;
        auto& owner = index.Owners.at(next.Owner);
        Adjust(owner, previous->second, false);
        Adjust(owner, next, true);
        previous->second.Upgrades = next.Upgrades;
        return;
    }
    Remove(building);
    auto& owner = index.Owners[next.Owner];
    Adjust(owner, next, true);
    if (next.FactorySlot >= 0) {
        next.Token = ++index.Sequence;
        owner.Factories[next.FactorySlot].emplace(next.Token, building);
    }
    owner.Buildings.insert(building);
    index.Buildings.emplace(building, next);
}

bool HasUpgrade(HouseClass const* owner, int type)
{
    auto found = State().Owners.find(owner);
    return found != State().Owners.end() && type >= 0 &&
        static_cast<std::size_t>(type) < found->second.Upgrades.size() && found->second.Upgrades[type] != 0;
}

Candidate NextFactory(HouseClass const* owner, RTTIType type, bool naval, std::uint64_t after)
{
    const int slot = FactorySlot(type, naval);
    auto found = State().Owners.find(owner);
    if (found == State().Owners.end() || slot < 0) return {};
    auto const& factories = found->second.Factories[slot];
    auto next = factories.upper_bound(after);
    return next == factories.end() ? Candidate{} : Candidate{next->second, next->first};
}
std::uint64_t LastToken() { return State().Sequence; }

void Forget(HouseClass const* owner)
{
    auto& index = State();
    auto found = index.Owners.find(owner);
    if (found == index.Owners.end()) return;
    // Drop only this owner's indexed records before its address can be reused.
    for (auto* building : found->second.Buildings) index.Buildings.erase(building);
    index.Owners.erase(found);
}
void Clear() { State().Buildings.clear(); State().Owners.clear(); State().Sequence = 0; }
void Rebuild()
{
    Clear();
    // Restored objects contain the authoritative slots and owner-relative factory order.
    for (int house = 0; house < Houses.Count(); ++house) {
        if (auto* owner = Houses[house]) {
            for (int n = 0; n < owner->Buildings.Count(); ++n) Synchronize(owner->Buildings[n]);
        }
    }
}
}
