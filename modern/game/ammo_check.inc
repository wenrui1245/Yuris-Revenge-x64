// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "weapon.h"

static void AmmoChecks(RulesClass &rules)
{
    HouseTypeClass country("AMMOHOUSE");
    HouseClass owner(&country);
    VehicleOrder vehicle("AMMOCAR");
    AircraftOrder slow("AMSLOW"), fast("AMFAST");
    WeaponTypeClass main("AMMAIN"), spare("AMSPARE");
    CCINIClass ini;
    Check(main.AmmoCost == 1 && vehicle.ReloadAmount == 1 && !vehicle.HasEmptyReloadAmount &&
        vehicle.NoAmmoWeapon == -1 && vehicle.NoAmmoAmount == 0, "default ammo settings retain vanilla costs");
    ini.Put_Int(main.Name(), "Ammo", 3);
    ini.Put_Int(spare.Name(), "Ammo", 0);
    ini.Put_Int(vehicle.Name(), "Ammo", 5);
    ini.Put_Int(vehicle.Name(), "Reload", 20);
    ini.Put_Int(vehicle.Name(), "ReloadAmount", 2);
    ini.Put_Int(vehicle.Name(), "NoAmmoWeapon", 1);
    ini.Put_Int(vehicle.Name(), "NoAmmoAmount", 2);
    Check(vehicle.TechnoTypeClass::Read_INI(ini) && main.Read_INI(ini) && spare.Read_INI(ini) &&
        main.AmmoCost == 3 && !main.HasAmmo(2) && main.HasAmmo(3) && main.HasAmmo(-1) &&
        spare.AmmoCost == 0 && spare.HasAmmo(0), "ammo cost distinguishes partial, unlimited and free fire");
    vehicle.Weapons[0].Weapon = &main;
    vehicle.Weapons[1].Weapon = &spare;
    Product unit(vehicle, owner, RTTI_UNIT);
    unit.Ammo = 5;
    unit.Spend_Ammo(main.AmmoCost);
    Check(unit.Ammo == 2 && unit.ReloadTimer.Value() == 20 && unit.What_Weapon_Should_I_Use(nullptr) == 1,
        "spending the configured amount reaches the inclusive low ammo threshold");
    unit.ReloadTimer = 7;
    unit.Spend_Ammo(spare.AmmoCost);
    unit.Spend_Ammo(main.AmmoCost);
    Check(unit.Ammo == 2 && unit.ReloadTimer.Value() == 7, "free or unaffordable shots do not reset reloading");
    unit.Ammo = 0;
    unit.ReloadTimer = 0;
    unit.Reload();
    Check(unit.Ammo == 2 && unit.ReloadTimer.Value() == 20, "empty reload inherits the normal amount without EmptyReload");
    CCINIClass layer;
    layer.Put_Int(vehicle.Name(), "ReloadAmount", -4);
    layer.Put_Int(vehicle.Name(), "EmptyReloadAmount", 3);
    vehicle.TechnoTypeClass::Read_INI(layer);
    unit.ReloadTimer = 0;
    unit.Reload();
    Check(unit.Ammo == 0 && unit.ReloadTimer.Value() == 20, "negative reload clamps at zero and rearms the timer");
    unit.ReloadTimer = 0;
    unit.Reload();
    Check(unit.Ammo == 3 && unit.What_Weapon_Should_I_Use(nullptr) == 0, "explicit empty recovery exits the forced slot");
    unit.ReloadTimer = 0;
    vehicle.ReloadAmount = INT_MAX;
    unit.Reload();
    Check(unit.Ammo == 5, "reload amount cannot wrap beyond capacity");
    unit.Ammo = 0;
    vehicle.EmptyReloadAmount = -1;
    unit.Reload();
    Check(unit.Ammo == 0 && unit.ReloadTimer.Value() == 0, "nonpositive empty amount disables recovery");
    Check(vehicle.LowAmmoSlot(-1) == -1, "unlimited ammunition never selects the low ammo slot");

    const auto oldRate = rules.ReloadRate;
    const auto savedFrame = Frame;
    Frame = 100;
    rules.ReloadRate = 0.1;
    ini.Put_String(fast.Name(), "ReloadRate", "0.02");
    Check(fast.Read_INI(ini) && slow.Dock_Reload_Delay() == 90 &&
        fast.Dock_Reload_Delay() == 18, "aircraft reload rate inherits or overrides the global interval");
    slow.MaxAmmo = fast.MaxAmmo = 5;
    slow.MaxStrength = fast.MaxStrength = 100;
    Product first(slow, owner, RTTI_AIRCRAFT), second(fast, owner, RTTI_AIRCRAFT);
    first.Strength = second.Strength = 100;
    first.Ammo = second.Ammo = 0;
    first.CurrentMission = second.CurrentMission = MISSION_SLEEP;
    first.ReloadTimer.Stop();
    second.ReloadTimer.Stop();
    struct Dock final : BuildingClass {
        using BuildingClass::BuildingClass;
        RadioMessageType Transmit_Message(RadioMessageType message, RadioClass *to) override
        {
            if (message == RADIO_PREPARED) return RADIO_NEGATIVE;
            if (message == RADIO_NEED_TO_MOVE) return RADIO_ROGER;
            RadioMessageParam param = 0;
            if (message == RADIO_RELOAD) return to->Receive_Message(this, message, param);
            return RADIO_NEGATIVE;
        }
    };
    BuildingTypeClass airport("AMDOCK");
    airport.IsCanUnitRepair = airport.IsCanUnitReload = true;
    Dock dock(&airport, &owner);
    dock.SetLinkCount(2);
    dock.RadioLinks[0] = &first;
    Check(dock.Do_MISSION_REPAIR() == 90 && !first.Ammo, "first docked aircraft waits for a complete interval");
    Frame += 5;
    dock.RadioLinks[1] = &second;
    Check(dock.Do_MISSION_REPAIR() == 18 && !second.Ammo, "a later faster aircraft brings forward the next dock wakeup");
    Frame += 18;
    Check(dock.Do_MISSION_REPAIR() == 18 && !first.Ammo && second.Ammo == 1 &&
        first.ReloadTimer.Value() == 67, "reload on one pad leaves the other deadline unchanged");
    dock.RadioLinks[1] = nullptr;
    Frame += 67;
    dock.Do_MISSION_REPAIR();
    Check(first.Ammo == 1 && second.Ammo == 1, "remaining pad reloads after the other aircraft leaves");
    dock.RadioLinks[0] = nullptr;
    rules.ReloadRate = oldRate;
    Frame = savedFrame;
}
