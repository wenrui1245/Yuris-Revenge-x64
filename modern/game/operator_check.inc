// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
static void OperatorCheck(HouseClass &owner, HouseTypeClass &country)
{
    using namespace AresOperator;
    InfantryTypeClass pilot("OP_PILOT"), passenger("OP_INF");
    VehicleOrder vehicle("OP_CAR");
    BuildingTypeClass tower("OP_TOWER");
    HouseClass enemy(&country);
    WarheadTypeClass wh("OP_WARHEAD");
    {
        WarheadTypeClass nuke("NUKE");
        Check(!wh.Impact.Flash && nuke.Impact.Flash == 30 && !nuke.Impact.HasPreAnim &&
            !wh.Impact.Frames() && wh.Impact.Rock && !wh.Impact.DestroysBridge(false) &&
            wh.Impact.DestroysBridge(true), "impact defaults retain the native nuke and bridge exceptions");
        CCINIClass hit;
        hit.Put_String(nuke.Name(), "PreImpactAnim", "none");
        hit.Put_String(nuke.Name(), "PreImpactAnim.Moves", "yes");
        hit.Put_Int(nuke.Name(), "NukeFlash.Duration", 0);
        hit.Put_String(nuke.Name(), "IonCannon", "yes");
        hit.Put_String(nuke.Name(), "IonCannon.Warhead", wh.Name());
        hit.Put_Int(nuke.Name(), "IonCannon.Damage", 0);
        hit.Put_String(nuke.Name(), "IonCannon.Blast", "none");
        hit.Put_String(nuke.Name(), "IonCannon.Beam", "none");
        hit.Put_String(nuke.Name(), "IonCannon.Rock", "no");
        hit.Put_String(nuke.Name(), "BridgeAbsoluteDestroyer", "no");
        const auto &fx = nuke.Impact;
        Check(nuke.Read_INI(hit) && !fx.Flash && fx.HasPreAnim && !fx.PreAnim && fx.Moves &&
            fx.Cannon && fx.Frames() == 79 && fx.HasSecondary && fx.Secondary == &wh &&
            fx.HasDamage && !fx.Damage && fx.HasBlast && !fx.Blast && fx.HasBeam && !fx.Beam &&
            !fx.Rock && !fx.DestroysBridge(true), "explicit none or zero overrides each impact default");
        CCINIClass layer;
        layer.Put_String(nuke.Name(), "IonCannon.Warhead", "none");
        layer.Put_Int(nuke.Name(), "IonCannon.Ripple", 0);
        layer.Put_Int(wh.Name(), "IonCannon.Ripple", 99);
        layer.Put_Int(wh.Name(), "NukeFlash.Duration", 12);
        layer.Put_String(wh.Name(), "BridgeAbsoluteDestroyer", "yes");
        Check(nuke.Read_INI(layer) && fx.Cannon && !fx.Frames() && fx.HasSecondary && !fx.Secondary &&
            wh.Read_INI(layer) && !wh.Impact.Cannon && wh.Impact.Frames() == 79 &&
            wh.Impact.Flash == 12 && wh.Impact.DestroysBridge(false),
            "ripple duration is clamped independently and can be disabled on an ion cannon");
    }
    CCINIClass ini;
    ini.Put_String(vehicle.Name(), "Operator", pilot.Name());
    ini.Put_String(tower.Name(), "Operator", "_ANY_");
    ini.Put_String(vehicle.Name(), "IronCurtain.Modifier", "50%");
    ini.Put_Int(wh.Name(), "IronCurtain.Duration", 30);
    ini.Put_Int(wh.Name(), "IronCurtain.Cap", 20);
    ini.Put_String(wh.Name(), "IronCurtain.Flash", "no");
    ini.Put_String(wh.Name(), "DeathWeapon.Suppress", pilot.Name());
    ini.Put_String(wh.Name(), "DeathWeapon.SuppressVehicles", "yes");
    ini.Put_String(wh.Name(), "VoiceDie.Override", "<none>");
    Check(vehicle.TechnoTypeClass::Read_INI(ini) && tower.TechnoTypeClass::Read_INI(ini) &&
        wh.Read_INI(ini) && !wh.CurtainLight(true) && wh.VoiceOverride == -1 && wh.DieOverride == -2 &&
        wh.SuppressesDeath(vehicle) && wh.SuppressesDeath(pilot) && !wh.SuppressesDeath(passenger),
        "iron flash, voice suppression and mixed death effect filters read independently");

    struct Driver final : InfantryClass {
        Driver(InfantryTypeClass *type, HouseClass *house) {
            Class = type; House = house; IsActive = true; IsInLimbo = false; Strength = 40;
        }
        ~Driver() override { Class = nullptr; House = nullptr; IsInLimbo = true; }
        bool Limbo() override { IsInLimbo = true; return true; }
        void Assign_Target(AbstractClass *target) override { TarCom = target; }
        void Assign_Destination(AbstractClass *target, bool) override { NavCom = target; }
        void QueueMission(MissionType mission, bool) override { CurrentMission = mission; }
    } driver(&pilot, &owner), other(&passenger, &owner);
    struct Vehicle final : UnitClass {
        Vehicle(UnitTypeClass *type, HouseClass *house) {
            Class = type; House = house; IsActive = true; IsInLimbo = false; Strength = 100;
        }
        ~Vehicle() override { Class = nullptr; House = nullptr; IsInLimbo = true; }
        int Get_Height_AGL() const override { return 0; }
    } car(&vehicle, &enemy), alternate(&vehicle, &enemy);
    vehicle.MaxStrength = 100;
    Check(!Operated(car) && Brightness(car, 100) == 65,
        "empty operator vehicle has no crew and uses operator brightness");
    car.EMPLockRemaining = 1;
    car.Deactivated = car.EMPDeactivated = true;
    AresEMP::Tick(car);
    Check(car.Deactivated && car.OperatorDeactivated && !car.EMPDeactivated,
        "EMP expiry hands control to the missing operator condition");
    car.Cargo.Attach(&other);
    Check(!Operated(car) && car.Cargo.OperatorPresent == 0, "unqualified cargo does not enable the vehicle");
    car.Cargo.Attach(&driver);
    Check(Operated(car) && car.Cargo.OperatorPresent == 1, "boarding invalidates the cached missing crew state");
    car.Cargo.Detach(&driver);
    driver.Next = nullptr;
    Check(!Operated(car), "removing the last operator disables the vehicle despite remaining cargo");
    car.Cargo.Detach_Object();
    car.Deactivated = car.OperatorDeactivated = false;
    BuildingClass depot(&tower, &owner);
    tower.Power = tower.MaxStrength = depot.Strength = 100;
    Check(!Operated(depot) && depot.Power_Output() == 100, "building operator never gates power generation");
    depot.Cargo.Attach(&other);
    Check(Operated(depot), "any passenger can operate a wildcard building");
    depot.Cargo.Detach_Object();
    tower.IsCanUnitRepair = true;
    Check(Operated(depot), "unit repair depots ignore operator requirements");
    Curtain(car, wh, &owner);
    Check((int)car.IronCurtainTimer == 15, "curtain modifier applies only to positive additions");
    Curtain(car, wh, &owner);
    Check((int)car.IronCurtainTimer == 20, "curtain stacking stops at the configured cap");
    wh.CurtainDuration = -5;
    Curtain(car, wh, &owner);
    Check((int)car.IronCurtainTimer == 15, "curtain reduction ignores modifier");
    wh.CurtainCap = 0;
    Curtain(car, wh, &owner);
    Check(!car.IsIronCurtained(), "negative duration with a zero cap clears protection");
    driver.IsInLimbo = false;
    pilot.IsVehicleThief = true;
    car.Position = driver.Position = Coord(100, 100, 0);
    alternate.Position = Coord(200, 100, 0);
    Check(TakeVehicle(driver) && driver.NavCom == &car && driver.TakeVehicleMode &&
        driver.CurrentMission == MISSION_CAPTURE, "script 67 selects the closest eligible vehicle");
    car.House = &owner;
    Check(TakeVehicle(driver) && driver.NavCom == &alternate, "script 67 can retarget after capture by an ally");
    alternate.House = &owner;
    Check(!TakeVehicle(driver) && !driver.NavCom && !driver.TakeVehicleMode && driver.CurrentMission == MISSION_GUARD,
        "script 67 stops when no eligible vehicle remains");
}
