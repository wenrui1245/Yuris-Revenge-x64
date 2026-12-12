// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "game/building_index.h"

static void RequirementsChecks(RulesClass &rules)
{
    auto savedMode = Session.Type;
    auto savedTheater = Scen->Theater;
    Session.Type = GAME_SKIRMISH;
    Scen->Theater = THEATER_SNOW;
    HouseTypeClass home("RQHOME"), foreign("RQAUX");
    HouseClass owner(&home), rival(&foreign);
    owner.IsHuman = true;
    owner.Control.TechLevel = 10;
    BuildingTypeClass first("RQFIRST"), second("RQSECOND"), blocker("RQBLOCK"), plans("RQPLANS");
    UnitTypeClass item("RQITEM"), miner("RQMINER");
    InfantryTypeClass worker("RQWORKER");
    CCINIClass ini;
    ini.Put_String("GenericPrerequisites", "RQYARD", "RQFIRST");
    ini.Put_String("GenericPrerequisites", "POWER", "RQSECOND");
    ini.Put_String("General", "PrerequisiteRqyardAlternate", "RQMINER,RQWORKER");
    ini.Put_String(item.Name(), "Prerequisite", "RQFIRST");
    ini.Put_String(item.Name(), "Prerequisite.List0", "RQYARD,POWER");
    ini.Put_Int(item.Name(), "Prerequisite.Lists", 1);
    ini.Put_String(item.Name(), "Prerequisite.List1", "RQBLOCK");
    ini.Put_String(item.Name(), "Prerequisite.RequiredTheaters", "SNOW,NEWURBAN");
    ini.Put_String(item.Name(), "Prerequisite.StolenTechs", "0,31");
    ini.Put_String(item.Name(), "Prerequisite.Negative", "RQPLANS");
    ini.Put_Int(item.Name(), "TechLevel", 1);
    AresRequirements::ReadGroups(rules, ini);
    Check(item.TechnoTypeClass::Read_INI(ini) && item.Prerequisite.Count() == 2 &&
        item.Requirements.Alternatives.Count() == 2, "List0 replaces primary prerequisites and keeps independent clauses");
    auto available = [&]() { return owner.Can_Build(&item, false, false) == 1; };
    owner.ABQuantity.Increment(first.HeapID);
    owner.ABQuantity.Increment(second.HeapID);
    owner.StolenTechs = 1;
    Check(!available(), "all stolen technologies including bit 31 are required");
    ini.Put_String(plans.Name(), "SpyEffect.Custom", "yes");
    ini.Put_String(plans.Name(), "SpyEffect.StolenTechIndex", "31");
    plans.Requirements.Read(ini, plans);
    BuildingClass source(&plans, &rival);
    source.Infiltrate(&owner);
    Check(owner.StolenTechs == 0x80000001u && available(), "custom infiltration unlocks multiple stolen technology requirements");
    owner.ABQuantity.Clear();
    owner.ABQuantity.Increment(first.HeapID);
    Check(!available(), "a partial conjunction cannot authorize construction");
    owner.ABQuantity.Increment(blocker.HeapID);
    Check(available(), "an independent alternative authorizes construction");
    owner.ABQuantity.Clear();
    owner.ABQuantity.Increment(second.HeapID);
    owner.AIQuantity.Increment(worker.HeapID);
    Check(available(), "an infantry alternate satisfies a generic group");
    owner.AIQuantity.Clear();
    owner.AUQuantity.Increment(miner.HeapID);
    Check(available(), "vehicle alternate and overridden built-in group satisfy List0");
    owner.AUQuantity.Clear();
    DynamicVectorClass<BuildingTypeClass const *> queue;
    queue.Add(&first); queue.Add(&second);
    Check(!owner.AI_Has_Prerequisites(&item, queue, 1) && owner.AI_Has_Prerequisites(&item, queue, 2),
        "AI planned prerequisites only read the completed planning prefix");
    item.PrerequisiteOverride.Add(second.HeapID);
    Check(available(), "override skips an unsatisfied primary clause");
    Scen->Theater = THEATER_LUNAR;
    Check(!available(), "override cannot bypass theater restrictions");
    Scen->Theater = THEATER_NEW_URBAN;
    owner.ABQuantity.Increment(plans.HeapID);
    Check(!available(), "override cannot bypass negative prerequisites");
    owner.ABQuantity.Clear();
    item.PrerequisiteOverride.Clear();
    owner.ABQuantity.Increment(blocker.HeapID);
    CCINIClass layer;
    layer.Put_String(item.Name(), "FactoryOwners", foreign.Name());
    item.Requirements.Read(layer, item);
    Check(!available(), "foreign plans are unavailable by default");
    plans.Requirements.AllPlans = true;
    source.House = &owner;
    source.IsActive = true;
    source.IsInLimbo = false;
    BuildingIndex::Synchronize(&source);
    Check(available(), "all-plans building uses its initial country after capture");
    item.Requirements.Forbidden = item.Requirements.Owners;
    Check(!available(), "a single source must pass both country filters");
    item.Requirements.Forbidden = 0;
    source.IsInLimbo = true;
    BuildingIndex::Synchronize(&source);
    Check(!available(), "losing a temporary source revokes plans");
    source.UpgradeLevel = 1;
    source.Upgrades[0] = &first;
    first.Requirements.Permanent = true;
    AresRequirements::Capture(source, owner);
    source.UpgradeLevel = 0;
    source.Upgrades[0] = nullptr;
    source.House = &rival;
    Check(available(), "a permanent upgrade grants plans beyond loss of the structure");

    BuildingClass grinder(&first, &owner);
    first.Grinding = true;
    CCINIClass reverse;
    reverse.Put_String(first.Name(), "ReverseEngineersVictims", "yes");
    reverse.Put_String(miner.Name(), "ReversedAs", item.Name());
    reverse.Put_String(first.Name(), "SpyEffect.Custom", "yes");
    reverse.Put_String(first.Name(), "SpyEffect.UndoReverseEngineer", "yes");
    first.Requirements.Read(reverse, first);
    miner.Requirements.Read(reverse, miner);
    item.Level = -1;
    owner.StolenTechs = 0;
    owner.UnitFactories = 1;
    item.Naval = false;
    owner.ABQuantity.Clear();
    Check(!available() && AresRequirements::Reverse(grinder, miner) && available() &&
        !AresRequirements::Reverse(grinder, miner), "reverse as grants a one-time bypass of technology and normal prerequisites");
    owner.ABQuantity.Increment(plans.HeapID);
    Check(!available(), "reverse engineering does not bypass a negative prerequisite");
    owner.ABQuantity.Clear();
    item.BuildLimit = 0;
    Check(!available(), "reverse engineering still honors build limits");
    item.BuildLimit = 1;
    item.Naval = true;
    owner.NumShipyards = 0;
    Check(!available(), "a land factory cannot produce a reversed ship");
    item.Naval = false;
    grinder.Infiltrate(&rival);
    Check(!available() && !owner.ReversedTypes.Count(), "spy reset revokes only the victim's reverse engineering");
    worker.Requirements.Reversible = false;
    Check(!AresRequirements::Reverse(grinder, worker), "non-reversible infantry never grants a blueprint");
    reverse.Put_String(miner.Name(), "ReversedAs", plans.Name());
    miner.Requirements.Read(reverse, miner);
    Check(AresRequirements::Reverse(grinder, miner) && AresRequirements::Reversed(owner, plans),
        "reverse as can grant a building blueprint");
    AresRequirements::Undo(owner);

    IStream *stream = nullptr;
    LARGE_INTEGER zero{};
    TypeList<AresRequirements::Group> groups;
    TypeList<int> clauses;
    bool roundTrip = SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) &&
        SUCCEEDED(rules.RequirementGroups.Save(stream)) && SUCCEEDED(item.Requirements.Alternatives.Save(stream)) &&
        SUCCEEDED(stream->Seek(zero, STREAM_SEEK_SET, nullptr)) && SUCCEEDED(groups.Load(stream)) &&
        SUCCEEDED(clauses.Load(stream)) && groups.Count() == rules.RequirementGroups.Count() &&
        clauses.Count() == 2 && clauses[0] == blocker.HeapID && clauses[1] == INT_MIN;
    if (stream) stream->Release();
    Check(roundTrip, "group records and alternative boundaries survive native list serialization");
    rules.RequirementGroups.Clear();
    rules.RequirementMembers.Clear();
    Session.Type = savedMode;
    Scen->Theater = savedTheater;
}
