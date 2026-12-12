// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
static void BountyChecks(RulesClass &rules)
{
    HouseTypeClass first("HUNTERS"), second("DONORS");
    HouseClass player(&first), enemy(&second);
    player.Credits = 0;
    VehicleOrder attacker("BTHUNT"), target("BTMARK");
    BuildingTypeClass gate("BTGATE");
    CCINIClass ini;
    ini.Put_String("General", "BountyEnablers", gate.Name());
    ini.Put_String("AudioVisual", "BountyDisplay", "yes");
    ini.Put_String(attacker.Name(), "Bounty", "yes");
    ini.Put_Int(target.Name(), "Bounty.Value", 30);
    ini.Put_Int(target.Name(), "Bounty.VeteranValue", 55);
    ini.Put_Int(target.Name(), "Bounty.EliteValue", 80);
    attacker.TechnoTypeClass::Read_INI(ini);
    target.TechnoTypeClass::Read_INI(ini);
    AresBounty::Read(rules, ini);
    Check(rules.BountyDisplay && attacker.Bounty && attacker.BountyDisplay == -1 && second.GivesBounty,
        "bounty settings inherit display and allow victims by default");
    Product hunter(attacker, player, RTTI_UNIT);
    Product veteran(target, enemy, RTTI_UNIT);
    veteran.Veterancy.Experience = 1.0f;
    AresBounty::Award(veteran, hunter);
    Check(!veteran.BountyAwarded && !player.Credits, "bounty requires an enabling building");
    player.ABQuantity.Increment(gate.HeapID);
    AresBounty::Award(veteran, hunter);
    AresBounty::Award(veteran, hunter);
    Check(veteran.BountyAwarded && player.Credits == 55, "veteran bounty is paid only once");
    Product elite(target, enemy, RTTI_UNIT);
    elite.Veterancy.Experience = 2.0f;
    Product friendly(attacker, enemy, RTTI_UNIT);
    AresBounty::Award(elite, friendly);
    Check(!elite.BountyAwarded, "friendly kills do not earn a bounty");
    CCINIClass layer;
    layer.Put_String(second.Name(), "GivesBounty", "no");
    second.Read_INI(layer);
    AresBounty::Award(elite, hunter);
    Check(!elite.BountyAwarded && !second.GivesBounty, "a country can opt out of bounties");
    second.GivesBounty = true;
    AresBounty::Award(elite, hunter);
    Check(player.Credits == 135, "elite bounty precedes veteran bounty");
    player.ABQuantity.Decrement(gate.HeapID);
    Product rookie(target, enemy, RTTI_UNIT);
    AresBounty::Award(rookie, hunter);
    Check(!rookie.BountyAwarded, "loss of the enabling building is effective immediately");
    layer.Put_String("General", "BountyEnablers", "<none>");
    layer.Put_String(attacker.Name(), "Bounty.Display", "no");
    layer.Put_Int(target.Name(), "Bounty.Value", -1000);
    layer.Put_Int(target.Name(), "Bounty.EliteValue", 90);
    AresBounty::Read(rules, layer);
    attacker.TechnoTypeClass::Read_INI(layer);
    target.TechnoTypeClass::Read_INI(layer);
    Check(attacker.BountyDisplay == 0 && !rules.BountyEnablers.Count() &&
        target.BountyValues[1] == -1000 && target.BountyValues[2] == 90,
        "map base value resets rank overrides before local overrides apply");
    AresBounty::Award(rookie, hunter);
    Check(rookie.BountyAwarded && !player.Credits, "a penalty cannot overdraw the bounty hunter");
    player.Credits = 100;
    target.BountyValues[0] = INT_MAX;
    Product expensive(target, enemy, RTTI_UNIT);
    AresBounty::Award(expensive, hunter);
    Check(player.Available_Money() > 100 && player.Credits == player.Available_Money(),
        "large bounties retain a positive representable cash balance");
    rules.BountyDisplay = false;
}
