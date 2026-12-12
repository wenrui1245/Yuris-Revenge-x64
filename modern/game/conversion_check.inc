// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "game/ares_conversion.h"
#include "aircraft.h"
#include "cell.h"

static void CheckTypeConversion(HouseClass &owner)
{
    UnitTypeClass base("CV_BASE"), veteran("CV_VET"), elite("CV_ELITE");
    InfantryTypeClass foot("CV_INF"), scout("CV_SCOUT");
    AircraftTypeClass air("CV_AIR"), jet("CV_JET");
    CCINIClass ini;
    ini.Put_String(base.Name(), "Promote.VeteranType", veteran.Name());
    ini.Put_String(base.Name(), "Promote.EliteType", elite.Name());
    ini.Put_String(base.Name(), "Promote.VeteranExperience", "-1.0");
    ini.Put_String(base.Name(), "Promote.EliteExperience", "-1.0");
    ini.Put_String(base.Name(), "Convert.Deploy", veteran.Name());
    ini.Put_String(base.Name(), "Convert.Water", elite.Name());
    ini.Put_String(base.Name(), "Convert.Script", foot.Name());
    ini.Put_Int(base.Name(), "TurretROT", 12);
    ini.Put_Int(base.Name(), "DeployDir", 3);
    ini.Put_String(elite.Name(), "Convert.Land", base.Name());
    ini.Put_String(elite.Name(), "Promote.VeteranType", veteran.Name());
    ini.Put_String(veteran.Name(), "Convert.Script", base.Name());
    ini.Put_String(foot.Name(), "Convert.Script", scout.Name());
    ini.Put_String(air.Name(), "Convert.Script", jet.Name());
    Check(base.TechnoTypeClass::Read_INI(ini) && base.Conversion.Veteran == &veteran &&
        base.Conversion.Elite == &elite && !base.Conversion.Script && base.Turret_Rate() == 12 &&
        base.Deploy_Direction(0) == 96, "conversion targets resolve only within category and apply facing overrides");
    veteran.Conversion.Read(ini, veteran);
    elite.Conversion.Read(ini, elite);
    foot.Conversion.Read(ini, foot);
    air.Conversion.Read(ini, air);
    base.MaxStrength = 200;
    veteran.MaxStrength = 100;
    elite.MaxStrength = 400;
    veteran.MaxAmmo = 3;
    veteran.IsCloakable = true;
    base.MaxAmmo = elite.MaxAmmo = 8;
    base.BuildLimit = 1;
    veteran.BuildLimit = 0;
    base.IsSimpleDeployer = true;
    base.DeploySound = -1;
    const auto cap = Rule->VeteranCap;
    Rule->VeteranCap = 2;
    struct TestUnit final : UnitClass {
        CellClass *Get_Cell_Ptr() const override { return CellUnder; }
        int Get_Height_AGL() const override { return 0; }
        CellClass *CellUnder = nullptr;
    } unit;
    CellClass tile;
    unit.CellUnder = &tile;
    unit.Class = &base;
    unit.House = &owner;
    unit.Strength = 100;
    unit.Ammo = 7;
    unit.IsInLimbo = true;
    unit.IsActive = true;
    owner.Tracking_Add(&unit);
    owner.IsRecalcNeeded = false;
    AresStatus::Promotion(unit);
    Check(unit.CurrentRanking == 2 && unit.Class == &base, "first rank observation does not promote");
    unit.Veterancy.Experience = 1.25f;
    AresStatus::Promotion(unit, true);
    Check(unit.CurrentRanking == 2 && unit.Class == &veteran && unit.Veterancy.Experience == 0.25f &&
        unit.Strength == 50 && unit.EstimatedHealth == 50 && unit.Ammo == 3 && unit.IsCloakable,
        "veteran conversion preserves health fraction, clips ammo and applies the original experience offset");
    Check(owner.IsRecalcNeeded && !owner.FUN_0050B370(&base) && owner.UQuantity.Peek(veteran.HeapID) == 1 &&
        !owner.AUQuantity.Peek(veteran.HeapID), "limbo conversion releases original build limit without adding active units");
    const auto locomotor = base.Locomotor;
    base.Locomotor.Data1 ^= 1;
    Check(!Ares_Convert_Script(unit) && unit.Class == &veteran && owner.UQuantity.Peek(veteran.HeapID) == 1,
        "script conversion cannot replace a locomotor or disturb the old counters on failure");
    base.Locomotor = locomotor;
    Check(Ares_Convert_Script(unit) && unit.Class == &base && unit.Ammo == 3 && !unit.IsCloakable &&
        owner.FUN_0050B370(&base), "script conversion restores ownership without replenishing ammunition");
    unit.Veterancy.Experience = 2;
    unit.CrateCloakable = true;
    Check(Ares_Convert_Promotion(unit) && unit.Class == &elite && unit.Veterancy.Is_Veteran() &&
        unit.Strength == 200 && unit.IsCloakable, "direct elite preserves crate cloak and skips cascading promotions");
    tile.Land = LAND_WATER;
    unit.IsInLimbo = false;
    owner.Tracking_Active_Add(&unit, false);
    unit.IsOnBridge = true;
    Check(Ares_Convert_Terrain(unit) && unit.Class == &base && !owner.AUQuantity.Peek(elite.HeapID) &&
        owner.AUQuantity.Peek(base.HeapID) == 1, "a bridge over water selects land and moves active ownership");
    tile.Land = LAND_BEACH;
    unit.IsOnBridge = false;
    Check(Ares_Convert_Terrain(unit) && unit.Class == &elite && !Ares_Convert_Terrain(unit),
        "beach selects water and leaves an already converted object unchanged");
    tile.Land = LAND_CLEAR;
    Ares_Convert_Terrain(unit);
    unit.Deploy();
    Check(Ares_Convert_Deploy(unit) && unit.Class == &veteran && !unit.Deployed,
        "instant simple deployment converts despite a zero build limit and releases movement");
    owner.Tracking_Active_Remove(&unit, false);
    unit.IsInLimbo = true;
    owner.Tracking_Remove(&unit);
    Check(!owner.UQuantity.Peek(veteran.HeapID) && !owner.AUQuantity.Peek(veteran.HeapID),
        "removing the converted unit releases its final counters");
    Ares_Convert_Script(unit);
    unit.Veterancy.Experience = 2;
    base.Conversion.EliteExperience = -3;
    Check(Ares_Convert_Promotion(unit) && unit.Veterancy.Experience == 0 && !unit.CountedAsOwned,
        "a large negative experience adjustment stops at rookie without registering an untracked unit");
    unit.Class = nullptr;
    Rule->VeteranCap = cap;

    InfantryClass soldier;
    AircraftClass plane;
    foot.MaxStrength = air.MaxStrength = 100;
    scout.MaxStrength = jet.MaxStrength = 10;
    soldier.Class = &foot;
    plane.Class = &air;
    soldier.House = plane.House = &owner;
    soldier.IsInLimbo = plane.IsInLimbo = true;
    soldier.Strength = plane.Strength = 1;
    soldier.Member = &plane;
    AresStatus::TeamAction(&soldier, 69, 40);
    AresStatus::TeamAction(&soldier, 70, 55);
    AresStatus::TeamAction(&soldier, 69, 10);
    Check((int)soldier.SonarLock == 40 && (int)plane.SonarLock == 40 && (int)plane.WeaponLock == 55,
        "team sonar and weapon locks are independent and do not shorten active effects");
    AresStatus::TeamAction(&soldier, 69, 0);
    AresStatus::TeamAction(&soldier, 70, 0);
    Check(!(int)soldier.SonarLock && !(int)plane.WeaponLock, "zero duration cancels a team lock");
    AresStatus::TeamAction(&soldier, 68, 0);
    soldier.Member = nullptr;
    Check(soldier.Class == &scout && soldier.Strength == 1 &&
        plane.Class == &jet && plane.Strength == 1 && !plane.CountedAsOwned,
        "infantry and aircraft keep at least one health and do not gain ownership registration");
    soldier.Class = nullptr;
    plane.Class = nullptr;

    auto saved = base.Conversion;
    saved.Swizzle();
    Check(SUCCEEDED(Swizzler.Here_I_Am(reinterpret_cast<SwizzleID>(&veteran), &elite)) &&
        SUCCEEDED(Swizzler.Here_I_Am(reinterpret_cast<SwizzleID>(&elite), &veteran)) &&
        SUCCEEDED(Swizzler.Reset()) && saved.Veteran == &elite && saved.Deploy == &elite &&
        saved.Elite == &veteran && saved.Water == &veteran, "conversion links remap to restored type identities");
    Swizzler.Discard();
    base.Detach(&veteran);
    Check(!base.Conversion.Veteran && !base.Conversion.Deploy && base.Conversion.Elite == &elite,
        "type invalidation removes every matching conversion link and preserves the rest");
    CCINIClass layer;
    layer.Put_String(base.Name(), "Convert.Water", "<none>");
    base.Conversion.Read(layer, base);
    Check(!base.Conversion.Water && base.Conversion.Elite == &elite,
        "map override clears an explicit conversion without changing inherited links");
}
