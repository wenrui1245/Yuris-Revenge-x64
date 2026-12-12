// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "always.h"
#include "geometry.h"
#include "building_index.h"
#include "ares_firestorm.h"
#include "ares_requirements.h"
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
    TechnoTypeClass const* Boon = nullptr;
    std::array<int, BUILDING_UPGRADE_MAX> Upgrades{-1, -1, -1};
    AresRequirements::Provider Plans;
    bool Academy = false, Cloner = false, Forwarder = false;
    int FactorySlot = -1;
    bool FirestormWall = false;
    std::uint64_t Token = 0;
};
struct OwnerState {
    AresRequirements::OwnerPlans Plans;
    std::vector<unsigned> Upgrades;
    std::unordered_map<TechnoTypeClass const*, unsigned> Boons;
    std::array<std::map<std::uint64_t, BuildingClass*>, 8> Factories;
    std::map<std::uint64_t, BuildingClass*> Academies, Cloners;
    std::map<std::uint64_t, BuildingClass*> Walls;
    std::unordered_set<BuildingClass const*> Buildings;
};
struct Index {
    std::map<int, BuildingClass*> Forwarders;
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
    if (record.Boon) {
        if (add) ++state.Boons[record.Boon];
        else if (auto it = state.Boons.find(record.Boon); it != state.Boons.end() && !--it->second)
            state.Boons.erase(it);
        record.Owner->Production_Status_Changed();
    }
    if (record.Plans.Country >= 0) {
        state.Plans.Adjust(record.Plans, record.FactorySlot, add);
        record.Owner->Production_Status_Changed();
    }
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

std::map<int, BuildingClass*> const& Forwarders() { return State().Forwarders; }

void Remove(BuildingClass const* building)
{
    auto& index = State();
    auto record = index.Buildings.find(building);
    if (record == index.Buildings.end()) return;
    if (record->second.Forwarder) index.Forwarders.erase(building->Fetch_ID());
    auto owner = index.Owners.find(record->second.Owner);
    if (owner != index.Owners.end()) {
        Adjust(owner->second, record->second, false);
        if (record->second.FactorySlot >= 0) owner->second.Factories[record->second.FactorySlot].erase(record->second.Token);
        if (record->second.Academy) owner->second.Academies.erase(record->second.Token);
        if (record->second.Cloner) owner->second.Cloners.erase(record->second.Token);
        if (record->second.FirestormWall) owner->second.Walls.erase(record->second.Token);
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
    if (building->Class->SecretLab) next.Boon = building->FUN_00459840();
    next.FactorySlot = FactorySlot(building->Class->ToBuild, building->Class->Naval);
    next.Plans = AresRequirements::Source(*building, next.FactorySlot);
    next.Academy = building->Class->FactoryRules.IsAcademy();
    next.Cloner = AresFactories::IsCloner(*building->Class);
    next.FirestormWall = building->Class->IsFirestormWall;
    next.Forwarder = AresPrism::CanForward(*building->Class);
    bool upgraded = false;
    // Read only the installed slots when an upgrade or presence event changes them.
    for (int slot = 0; slot < BUILDING_UPGRADE_MAX && slot < building->UpgradeLevel; ++slot) {
        if (auto* type = building->Upgrades[slot]) {
            const int id = type->Fetch_Heap_ID();
            if (id >= 0 && id < BuildingTypes.Count()) { next.Upgrades[slot] = id; upgraded = true; }
        }
    }
    if (!next.Boon && !next.FirestormWall && !next.Academy && !next.Cloner && !next.Forwarder && next.FactorySlot < 0 && !upgraded && next.Plans.Country < 0) { Remove(building); return; }
    auto& index = State();
    auto previous = index.Buildings.find(building);
    if (previous != index.Buildings.end() && previous->second.Owner == next.Owner &&
        previous->second.Academy == next.Academy && previous->second.Cloner == next.Cloner &&
        previous->second.FirestormWall == next.FirestormWall &&
        previous->second.Forwarder == next.Forwarder && previous->second.FactorySlot == next.FactorySlot) {
        if (previous->second.Upgrades == next.Upgrades && previous->second.Plans == next.Plans &&
            previous->second.Boon == next.Boon) return;
        auto& owner = index.Owners.at(next.Owner);
        Adjust(owner, previous->second, false);
        Adjust(owner, next, true);
        previous->second.Upgrades = next.Upgrades;
        previous->second.Boon = next.Boon;
        previous->second.Plans = next.Plans;
        return;
    }
    Remove(building);
    auto& owner = index.Owners[next.Owner];
    Adjust(owner, next, true);
    if (next.FirestormWall || next.FactorySlot >= 0 || next.Academy || next.Cloner) next.Token = ++index.Sequence;
    if (next.FirestormWall) owner.Walls.emplace(next.Token, building);
    if (next.Academy) owner.Academies.emplace(next.Token, building);
    if (next.Cloner) owner.Cloners.emplace(next.Token, building);
    if (next.Forwarder) index.Forwarders.emplace(building->Fetch_ID(), building);
    if (next.FactorySlot >= 0) {
        owner.Factories[next.FactorySlot].emplace(next.Token, building);
    }
    owner.Buildings.insert(building);
    index.Buildings.emplace(building, next);
}

unsigned FactoryCountries(HouseClass const* owner, RTTIType type, bool naval)
{
    const int slot = FactorySlot(type, naval);
    auto found = State().Owners.find(owner);
    return found == State().Owners.end() || slot < 0 ? 0u : found->second.Plans.Countries(slot);
}

bool HasBoon(HouseClass const* owner, TechnoTypeClass const* type)
{
    auto found = State().Owners.find(owner);
    return found != State().Owners.end() && found->second.Boons.contains(type);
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
Candidate NextProvider(HouseClass const* owner, bool academy, std::uint64_t after)
{
    auto found = State().Owners.find(owner);
    if (found == State().Owners.end()) return {};
    auto const& providers = academy ? found->second.Academies : found->second.Cloners;
    auto next = providers.upper_bound(after);
    return next == providers.end() ? Candidate{} : Candidate{next->second, next->first};
}
std::uint64_t LastToken() { return State().Sequence; }
Candidate NextWall(HouseClass const* owner, std::uint64_t after)
{
    auto found = State().Owners.find(owner);
    if (found == State().Owners.end()) return {};
    auto const& walls = found->second.Walls;
    auto next = walls.upper_bound(after);
    return next == walls.end() ? Candidate{} : Candidate{next->second, next->first};
}

void Forget(HouseClass const* owner)
{
    AresFirestorm::Forget(owner);
    auto& index = State();
    auto found = index.Owners.find(owner);
    if (found == index.Owners.end()) return;
    // Drop only this owner's indexed records before its address can be reused.
    for (auto* building : found->second.Buildings) {
        index.Forwarders.erase(building->Fetch_ID());
        index.Buildings.erase(building);
    }
    index.Owners.erase(found);
}
void Clear() { State().Forwarders.clear(); State().Buildings.clear(); State().Owners.clear(); State().Sequence = 0; AresFirestorm::Clear(); }
void Rebuild()
{
    Clear();
    // Restored objects contain the authoritative slots and owner-relative factory order.
    for (int house = 0; house < Houses.Count(); ++house) {
        if (auto* owner = Houses[house]) {
            if (owner->FirestormDefenseActivated) AresFirestorm::Restore(owner);
            for (int n = 0; n < owner->Buildings.Count(); ++n) Synchronize(owner->Buildings[n]);
        }
    }
}
}
