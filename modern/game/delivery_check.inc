// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
static void DeliveryChecks(RulesClass &rules)
{
    SideClass side("DLVSIDE");
    InfantryTypeClass crew("DLVGI");
    UnitTypeClass tank("DLVTANK");
    BuildingTypeClass pad("DLVPAD");
    HouseTypeClass country("DLVNAT");
    AircraftTypeClass basic("DLVAIR"), second("DLVAIR2"), third("DLVAIR3");
    SuperWeaponTypeClass drop("DLVDROP"), spy("DLVSPY"), pods("DLVPODS"), units("DLVUNIT"), iron("DLVIRON");
    CCINIClass ini;
    ini.Put_String(country.Name(), "Side", side.Name());
    Check(country.Read_INI(ini) && country.Side == Sides.ID(&side), "delivery country resolved");
    HouseClass owner(&country);
    ini.Put_String(drop.Name(), "Type", "ParaDrop");
    ini.Put_Int(drop.Name(), "ParaDrop.Count", 1);
    ini.Put_Int(drop.Name(), "ParaDrop.DLVSIDE.Count", 2);
    ini.Put_Int(drop.Name(), "ParaDrop.DLVNAT.Count", 3);
    ini.Put_String(drop.Name(), "ParaDrop.Aircraft", basic.Name());
    ini.Put_String(drop.Name(), "ParaDrop.Types", crew.Name());
    ini.Put_String(drop.Name(), "ParaDrop.Num", "2");
    ini.Put_String(drop.Name(), "ParaDrop.DLVNAT.Aircraft", second.Name());
    ini.Put_String(drop.Name(), "ParaDrop.Plane2.Types", "DLVTANK,BAD,DLVGI");
    ini.Put_String(drop.Name(), "ParaDrop.Plane2.Num", "1,9,2");
    ini.Put_String(drop.Name(), "ParaDrop.DLVSIDE.Plane2.Aircraft", third.Name());
    ini.Put_String(drop.Name(), "ParaDrop.DLVNAT.Plane2.Num", "9");
    ini.Put_String(drop.Name(), "ParaDrop.DLVNAT.Plane3.Types", tank.Name());
    ini.Put_String(drop.Name(), "ParaDrop.DLVNAT.Plane3.Num", "4");
    auto &cfg = drop.Delivery;
    Check(drop.Read_INI(ini) && AresDelivery::Handles(drop) && cfg.Number(owner) == 3,
          "country overrides side and default aircraft count");
    AresDrop::Manifest cargo{};
    Check(cfg.Resolve(owner, 1, false, cargo) == &second && cargo.Size() == 1 &&
          cargo.At(0) == &crew && (*cargo.Counts)[cargo.First] == 2, "country plane inherits default payload");
    Check(cfg.Resolve(owner, 2, false, cargo) == &third && cargo.Size() == 3 && cargo.At(0) == &tank &&
          !cargo.At(1) && cargo.At(2) == &crew && (*cargo.Counts)[cargo.First + 2] == 2,
          "numbered aircraft and paired manifests resolve independently without shifting unknown slots");
    Check(cfg.Resolve(owner, 3, true, cargo) == &second && cargo.Size() == 1 &&
          cargo.At(0) == &tank && (*cargo.Counts)[cargo.First] == 4, "American drop honors explicit country manifest");
    {
        IStream *stream = nullptr;
        LARGE_INTEGER zero{};
        AresDelivery::Config saved;
        bool ok = SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) && SUCCEEDED(cfg.Save(stream)) &&
            SUCCEEDED(stream->Seek(zero, STREAM_SEEK_SET, nullptr)) && SUCCEEDED(saved.Load(stream));
        for (void *p : {static_cast<void *>(&basic), static_cast<void *>(&second), static_cast<void *>(&third),
                        static_cast<void *>(&tank), static_cast<void *>(&crew)})
            ok = ok && SUCCEEDED(Swizzler.Here_I_Am(reinterpret_cast<SwizzleID>(p), p));
        Check(ok && SUCCEEDED(Swizzler.Reset()) && saved.Resolve(owner, 2, false, cargo) == &third &&
              cargo.Size() == 3 && cargo.At(0) == &tank && !cargo.At(1) && cargo.At(2) == &crew,
              "delivery aircraft and cargo identities survive a stream round trip");
        Swizzler.Discard();
        if (stream) stream->Release();
    }
    CCINIClass map;
    map.Put_String(drop.Name(), "ParaDrop.Plane2.Types", "DLVGI");
    map.Put_String(drop.Name(), "ParaDrop.Plane2.Num", "7");
    cfg.Read(map, drop);
    cfg.Detach(&third);
    Check(cfg.Payload.Count() == 3 && cfg.Resolve(owner, 2, false, cargo) == &second && cargo.Size() == 1 &&
          cargo.At(0) == &crew && (*cargo.Counts)[cargo.First] == 7, "map replaces payload and missing plane falls back");
    ini.Put_String(spy.Name(), "Type", "SpyPlane");
    ini.Put_String(spy.Name(), "SpyPlane.Type", basic.Name());
    ini.Put_String(spy.Name(), "SpyPlane.Mission", "Attack");
    ini.Put_Int(spy.Name(), "SpyPlane.Count", 2);
    Check(spy.Read_INI(ini) && spy.Delivery.Spy == &basic && spy.Delivery.Mission == MISSION_ATTACK &&
          spy.SpyPlaneCount == 2, "reconnaissance plane, mission and flight size");
    ini.Put_String(pods.Name(), "Type", "DropPod");
    ini.Put_String(pods.Name(), "DropPod.Types", "DLVGI,DLVTANK,DLVGI");
    ini.Put_String(pods.Name(), "DropPod.Veterancy", "1.5");
    ini.Put_Int(pods.Name(), "DropPod.Minimum", 2);
    ini.Put_Int(pods.Name(), "DropPod.Maximum", 5);
    Check(pods.Read_INI(ini) && pods.Delivery.Pods.Count() == 2 && pods.Delivery.Pods[1] == &crew &&
          pods.Delivery.Minimum == 2 && pods.Delivery.Maximum == 5 && pods.Delivery.Veterancy == 1.5f,
          "drop pods accept only infantry and retain duplicate weights");
    ini.Put_String(units.Name(), "Type", "UnitDelivery");
    ini.Put_String(units.Name(), "Deliver.Types", "DLVGI,DLVTANK,DLVAIR,DLVPAD");
    ini.Put_String(units.Name(), "Deliver.Owner", "neutral");
    ini.Put_String(units.Name(), "Deliver.BaseNormal", "no");
    Check(units.Read_INI(ini) && units.Delivery.Delivery.Count() == 4 && units.Delivery.Delivery[2] == &basic &&
          units.Delivery.Delivery[3] == &pad && units.Delivery.Owner == 2 && !units.Delivery.BaseNormal,
          "mixed unit delivery supports neutral ownership and disabling base expansion");
    {
        const Cell cell(8, 8);
        const auto oldPlayer = PlayerPtr;
        const auto oldRect = Map.PlayRect;
        const auto oldMode = Map.IsTargettingMode;
        const auto oldPending = Map.PendingObject;
        PlayerPtr = &owner;
        Map.PlayRect = Rect(0, 0, 10, 10);
        Map.PendingObject = nullptr;
        drop.Action = units.Action = ACTION_PARA_DROP;
        units.SW.MaxRange = 1;
        drop.SW.Inhibitors.Words.Add(0);
        Map.IsTargettingMode = units.HeapID;
        Check(Map.What_Action(cell, nullptr, true) == ACTION_NO_FORCE_SHIELD,
              "the selected power controls the cursor when multiple actions are identical");
        Map.IsTargettingMode = drop.HeapID;
        Check(Map.What_Action(cell, nullptr, true) == ACTION_PARA_DROP,
              "switching powers invalidates the local range preview");
        drop.SW.MaxRange = 1;
        Check(Map.What_Action(cell, nullptr, false) == ACTION_NO_FORCE_SHIELD,
              "a released click rechecks eligibility even within the preview frame");
        PlayerPtr = oldPlayer;
        Map.PlayRect = oldRect;
        Map.IsTargettingMode = oldMode;
        Map.PendingObject = oldPending;
    }
    int safe = rules.AISafeDistance, friendly = rules.AIFriendlyDistance;
    rules.AISafeDistance = 10;
    rules.AIFriendlyDistance = INT_MIN;
    Check(AresDelivery::Distance(rules, -3, true) == 7, "friendly gather defaults to safe distance");
    rules.AIFriendlyDistance = 7;
    Check(AresDelivery::Distance(rules, -1, true) == 6 && AresDelivery::Distance(rules, 3, false) == 13 &&
          AresDelivery::Distance(rules, INT_MAX, true) == MAP_CELL_W, "gather distances use signed bounded offsets");
    rules.AISafeDistance = safe;
    rules.AIFriendlyDistance = friendly;
    iron.Type = SUPER_IRON_CURTAIN;
    iron.SW.Group = 3;
    iron.RechargeTime = 100;
    auto curtain = owner.SuperWeapon[iron.HeapID];
    auto ready = rules.AIMinorSuperReadyPercent;
    rules.AIMinorSuperReadyPercent = 0.9f;
    curtain->IsPresent = true;
    curtain->IsReady = false;
    curtain->Control = 5;
    Check(!AresDelivery::Iron(owner, CELL_NONE, 3) && AresDelivery::Iron(owner, CELL_NONE, 4),
          "script 55 waits only on almost recharged Iron Curtain powers in its group");
    curtain->Control = 50;
    Check(AresDelivery::Iron(owner, CELL_NONE, 3), "script 55 continues while charge is low");
    rules.AIMinorSuperReadyPercent = ready;

    // Use an actual team damage notification, without ticking a map or an AI script.
    struct SquadUnit final : UnitClass {
        ~SquadUnit() override { Class = nullptr; House = nullptr; IsInLimbo = true; }
    };
    TeamTypeClass teamType("DLVTEAM");
    HouseClass enemy(&country);
    WeaponTypeClass gun("DLVGUN");
    tank.Weapons[0].Weapon = &gun;
    SquadUnit guard, attacker;
    guard.Class = attacker.Class = &tank;
    guard.House = &owner;
    attacker.House = &enemy;
    attacker.IsActive = true;
    attacker.Strength = 100;
    attacker.IsInLimbo = false;
    TeamClass team(nullptr, &owner);
    team.Class = &teamType;
    team.Member = &guard;
    team.IsMoving = true;
    auto retaliation = rules.TeamRetaliate;
    rules.TeamRetaliate = false;
    team.Took_Damage(&guard, RESULT_LIGHT, &attacker);
    Check(!team.Target, "team retaliation disabled by default");
    rules.TeamRetaliate = true;
    tank.ConsideredAircraft = true;
    team.Took_Damage(&guard, RESULT_LIGHT, &attacker);
    tank.ConsideredAircraft = false;
    attacker.IsInLimbo = true;
    team.Took_Damage(&guard, RESULT_LIGHT, &attacker);
    attacker.IsInLimbo = false;
    team.Took_Damage(&guard, RESULT_DESTROYED, &attacker);
    Check(!team.Target, "team ignores airborne and off-map attackers and fatal hits");
    team.Took_Damage(&guard, RESULT_LIGHT, &attacker);
    Check(team.Target == &attacker, "team focuses an eligible hostile attacker after surviving a hit");
    team.Target = nullptr;
    team.Class = nullptr;
    team.Member = nullptr;
    tank.Weapons[0].Weapon = nullptr;
    rules.TeamRetaliate = retaliation;
}
