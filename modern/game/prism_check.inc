// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "bullet.h"
#include "bullettype.h"
#include "laser.h"
#include "weapon.h"

static void PrismChecks(RulesClass &rules)
{
    struct Site final : BuildingClass {
        using BuildingClass::BuildingClass;
        int Slot = -1, Depth = 0;
        BulletClass *Shot = nullptr;
        Coord Render_Coord() const override { return PositionCoord; }
        FireErrorType Can_Fire(AbstractClass *, int, bool) const override { return FIRE_OK; }
        BulletClass *Fire_At(AbstractClass *, int slot) override
        {
            Slot = slot;
            Depth = SupportingPrisms;
            return Shot;
        }
    };

    const int start = Frame;
    auto *old = rules.PrismType;
    HouseTypeClass country("PRCOUNTRY");
    HouseClass owner(&country), allied(&country);
    BuildingTypeClass master("PRMAIN"), relay("PRRELAY");
    rules.PrismType = &master;
    Check(AresPrism::CanForward(master) && AresPrism::CanAttack(master) &&
        !AresPrism::CanAttack(relay) && !AresPrism::CanForward(relay),
        "only PrismType inherits both prism roles");
    WeaponTypeClass support("PRBEAM"), elite("PRELITE");
    CCINIClass ini;
    ini.Put_String(master.Name(), "PrismForwarding", "attack");
    ini.Put_Int(master.Name(), "PrismForwarding.MaxFeeds", 1);
    ini.Put_Int(master.Name(), "PrismForwarding.MaxNetworkSize", 2);
    ini.Put_Int(master.Name(), "PrismForwarding.MaxChainLength", -1);
    ini.Put_Int(master.Name(), "PrismForwarding.ChargeDelay", 2);
    ini.Put_String(relay.Name(), "PrismForwarding", "forward");
    ini.Put_String(relay.Name(), "PrismForwarding.Targets", "PRMAIN,PRRELAY");
    ini.Put_String(relay.Name(), "PrismForwarding.SupportWeapon", support.Name());
    ini.Put_String(relay.Name(), "PrismForwarding.EliteSupportWeapon", elite.Name());
    ini.Put_String(relay.Name(), "PrismForwarding.SupportModifier", "150%");
    ini.Put_Int(relay.Name(), "PrismForwarding.DamageAdd", -5);
    ini.Put_Int(relay.Name(), "PrismForwarding.Intensity", 2);
    ini.Put_Int(relay.Name(), "PrismForwarding.ChargeDelay", 2);
    ini.Put_Int(relay.Name(), "PrismForwarding.MaxFeeds", 1);
    ini.Put_Int(support.Name(), "Range", 3);
    ini.Put_Int(support.Name(), "MinimumRange", 1);
    ini.Put_Int(support.Name(), "ROF", 13);
    ini.Put_String(support.Name(), "IsLaser", "yes");
    ini.Put_Int(support.Name(), "LaserThickness", 4);
    ini.Put_String(support.Name(), "Laser.LegacyBlend", "25%");
    ini.Put_Int(support.Name(), "LaserDuration", 17);
    ini.Put_Int(elite.Name(), "Range", -2);
    ini.Put_Int(elite.Name(), "ROF", 19);
    master.Prism.Read(ini, master.Name(), nullptr);
    relay.Prism.Read(ini, relay.Name(), nullptr);
    support.Read_INI(ini);
    elite.Read_INI(ini);
    Check(!AresPrism::CanForward(master) && AresPrism::CanAttack(master) &&
        !AresPrism::CanAttack(relay) && AresPrism::CanForward(relay) &&
        relay.Prism.Support == &support && relay.Prism.Elite == &elite &&
        relay.Prism.Targets.Contains(master.HeapID) && relay.Prism.Targets.Contains(relay.HeapID),
        "attack and forward roles resolve targets and support-only weapons");
    master.DelayedFireDelay = relay.DelayedFireDelay = 3;
    relay.Prism.Alternate[0] = true;
    relay.AlternativeFLH[0] = Coord(0, 0, 173);
    const int lasers = LaserDrawClass::LaserDraws.Count();
    master.Weapons[0].Weapon = &support;
    master.Weapons[1].Weapon = &elite;
    BulletTypeClass round("PRSHOT");
    BulletClass bullet;
    bullet.Class = &round;
    bullet.Strength = 50;
    bullet.DamageMultiplier = 256;
    Site root(&master, &owner), farTower(&relay, &owner), nearTower(&relay, &owner), extra(&relay, &owner);
    auto place = [](Site &tower, int x) {
        tower.PositionCoord = Coord(x, 0, 0);
        tower.IsActive = tower.IsPoweredOn = tower.IsOn = true;
        tower.IsInLimbo = false;
        tower.Strength = 100;
        tower.CurrentMission = MISSION_GUARD;
        tower.MissionQueue = MISSION_NONE;
        tower.Arm = 0;
        BuildingIndex::Synchronize(&tower);
    };
    place(root, 0);
    place(farTower, 4 * CELL_LEPTON);
    place(nearTower, 2 * CELL_LEPTON);
    place(extra, 6 * CELL_LEPTON);
    root.Shot = &bullet;
    root.TarCom = &extra;
    root.IsOverpowered = true;
    farTower.Veterancy.Experience = 2.0f;
    AresPrism::Start(root);
    Check(nearTower.PrismSupportTarget == &root && farTower.PrismSupportTarget == &nearTower &&
        !extra.Prism.Root && farTower.Prism.Charging && !nearTower.Prism.Charging &&
        nearTower.Prism.Wait == 2 && root.Prism.Wait == 4, "prism BFS limits network size and charges from farthest first");
    for (int i = 1; i <= 7; ++i) {
        Frame = start + i;
        root.Run_Delayed_Fire();
        nearTower.Run_Delayed_Fire();
        farTower.Run_Delayed_Fire();
        std::printf("PRISM frame=%d support=%d,%d,%d wait=%u,%u,%u arm=%d,%d slot=%d damage=%d scale=%d\n",
            i, root.SupportingPrisms, nearTower.SupportingPrisms, farTower.SupportingPrisms,
            root.Prism.Wait, nearTower.Prism.Wait, farTower.Prism.Wait, int(nearTower.Arm), int(farTower.Arm),
            root.Slot, bullet.Strength, bullet.DamageMultiplier);
        if (i == 3) Check(farTower.Arm == 19 && nearTower.SupportingPrisms == 1 &&
            root.SupportingPrisms == 0 && !farTower.Prism.Root, "elite relay delivers one link and rearms without firing a projectile");
        if (i == 5) Check(nearTower.Arm == 13 && root.SupportingPrisms == 2 &&
            !root.Prism.First && root.Slot == -1, "successive prism links transfer before the master fires");
    }
    Check(root.Slot == 1 && root.Depth == 2 && bullet.Strength == 40 && bullet.DamageMultiplier == 1024 &&
        !root.Prism.Root && !root.PrismStage && nearTower.Slot == -1 && farTower.Slot == -1,
        "overpowered master applies both flat bonuses before two additive 150 percent boosts");
    auto *beam = LaserDrawClass::LaserDraws.Count() > lasers ? LaserDrawClass::LaserDraws[lasers] : nullptr;
    Check(beam && beam->Start.Z == 173 && beam->Duration == 17 && beam->Thickness == 6 && beam->LegacyBlend == 64 &&
        beam->IsSupported, "relay visual uses its alternate firing origin, duration and per-link intensity");
    delete beam;
    nearTower.Arm = farTower.Arm = 0;
    master.Prism.Length = 1;
    AresPrism::Start(root);
    Check(nearTower.PrismSupportTarget == &root && !farTower.Prism.Root, "chain cap stops subsequent relay layers");
    nearTower.Deactivated = true;
    nearTower.Run_Delayed_Fire();
    Check(!nearTower.PrismSupportTarget && !root.Prism.First && !root.SupportingPrisms, "offline relay drops unspent power");
    AresPrism::Cancel(root);
    nearTower.Deactivated = false;
    nearTower.House = &allied;
    ++ScenarioInit;
    allied.Make_Ally(&owner, false);
    --ScenarioInit;
    nearTower.PositionCoord = Coord(CELL_LEPTON / 2, 0, 0);
    relay.Prism.Allies = true;
    AresPrism::Start(root);
    Check(farTower.PrismSupportTarget == &root && !nearTower.Prism.Root, "minimum range excludes adjacent relay and elite unlimited range reaches master");
    AresPrism::Cancel(root);
    nearTower.PositionCoord = Coord(2 * CELL_LEPTON, 0, 0);
    relay.Prism.Roles = AresPrism::Both;
    relay.Prism.BreakSupport = true;
    AresPrism::Start(root);
    const auto started = nearTower.Prism.Start;
    Frame++;
    nearTower.TarCom = &extra;
    AresPrism::Start(nearTower);
    Check(!root.Prism.First && nearTower.Prism.Root == &nearTower && nearTower.Prism.Start == started &&
        nearTower.PrismStage == 1, "allied relay breaks support without restarting its charge");
    AresPrism::Cancel(nearTower);
    AresPrism::Cancel(root);
    nearTower.House = &owner;
    nearTower.TarCom = root.TarCom = nullptr;
    root.IsInLimbo = farTower.IsInLimbo = nearTower.IsInLimbo = extra.IsInLimbo = true;
    rules.PrismType = old;
    Frame = start;
}
