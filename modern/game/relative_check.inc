// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "terrain.h"
#include "warhead.h"

static void RelativeChecks(RulesClass &rules)
{
    const auto red = rules.ConditionRed, yellow = rules.ConditionYellow, veteranArmor = rules.VeteranArmor;
    rules.ConditionRed = 0.25;
    rules.ConditionYellow = 0.5;
    rules.VeteranArmor = 2;
    HouseTypeClass country("REL_COUNTRY");
    country.ArmorUnitsMult = 2;
    HouseClass owner(&country);
    VehicleOrder type("REL_UNIT");
    type.MaxStrength = 400;
    type.VeteranAbilities[ABILITY_STRONGER] = true;
    Product target(type, owner, RTTI_UNIT), firer(type, owner, RTTI_UNIT);
    target.Strength = 320;
    WarheadTypeClass wh("REL_WH");
    Check(!wh.Uses_Relative_Damage() && !wh.Culling, "relative damage and culling are opt-in");
    CCINIClass ini;
    ini.Put_String(wh.Name(), "RelativeDamage", "yes");
    ini.Put_Int(wh.Name(), "RelativeDamage.Buildings", 15);
    ini.Put_Int(wh.Name(), "RelativeDamage.Aircraft", 30);
    ini.Put_Int(wh.Name(), "RelativeDamage.Infantry", -25);
    ini.Put_Int(wh.Name(), "RelativeDamage.Terrain", 50);
    Check(wh.Read_INI(ini) && wh.Uses_Relative_Damage() && wh.RelativePercent.Buildings == 15,
        "relative percentages load from the native warhead section");
    int damage = 99;
    target.Take_Damage(damage, 0, &wh);
    Check(!damage && target.Strength == 320, "an omitted relative category bypasses the minimum damage floor");
    type.Organic = true;
    Check(wh.Relative_Damage(target, 99) == 80 && wh.Relative_Damage(target, -1) == -80,
        "organic vehicles use the infantry percentage of current health and the dummy sign");
    type.Organic = false;
    type.ConsideredAircraft = true;
    Check(wh.Relative_Damage(target, 1) == 120, "aircraft-like vehicles use aircraft maximum health percentages");
    type.ConsideredAircraft = false;
    CCINIClass layer;
    layer.Put_Int(wh.Name(), "RelativeDamage.Vehicles", 40);
    layer.Put_String(wh.Name(), "Wood", "yes");
    wh.Read_INI(layer);
    TerrainTypeClass treeType("REL_TREE");
    treeType.MaxStrength = 100;
    TerrainClass tree(&treeType, CELL_NONE);
    damage = 1;
    tree.Take_Damage(damage, 0, &wh);
    Check(tree.Strength == 50 && damage == 50, "terrain receives its inherited percentage exactly once");
    target.Veterancy.Experience = 1.0f;
    wh.Modifier[type.Armor] = 0.5;
    damage = 1;
    target.Take_Damage(damage, 0, &wh);
    Check(target.Strength == 300 && damage == 20, "country, veterancy and Verses each scale relative damage once");
    damage = -1;
    target.Take_Damage(damage, 0, &wh);
    Check(target.Strength == 320 && damage == -20, "negative dummy damage heals using the same relative modifiers");
    damage = 7;
    target.Take_Damage(damage, 0, &wh, nullptr, true);
    Check(target.Strength == 313 && damage == 7, "forced damage bypasses relative conversion");
    wh.Temporal = true;
    Check(!wh.Uses_Relative_Damage(), "temporal weapons keep their native special damage");
    wh.Temporal = false;
    wh.Psychedelic = true;
    Check(!wh.Uses_Relative_Damage(), "psychedelic weapons keep their native special damage");

    WarheadTypeClass cull("REL_CULL");
    CCINIClass settings;
    settings.Put_String(cull.Name(), "Culling", "yes");
    cull.Read_INI(settings);
    target.Strength = 200;
    const auto before = Scen->RandomNumber.Diagnostic_State_Hash();
    Check(!cull.Should_Cull(target, &firer), "rookie culling excludes yellow health by default");
    firer.Veterancy.Experience = 1.0f;
    Check(!cull.Should_Cull(target, &firer), "veteran culling also requires red health by default");
    firer.Veterancy.Experience = 2.0f;
    Check(cull.Should_Cull(target, &firer), "elite firers can cull yellow health by default");
    target.Strength = 100;
    Check(cull.Should_Cull(target, nullptr), "a hit without a firer uses the rookie health threshold");
    CCINIClass overrideIni;
    overrideIni.Put_Int(cull.Name(), "Culling.Chance", 0);
    overrideIni.Put_Int(cull.Name(), "Culling.RookieChance", 100);
    overrideIni.Put_Int(cull.Name(), "Culling.RookieBelowHealth", 25);
    overrideIni.Put_Int(cull.Name(), "Culling.VeteranBelowHealth", -2);
    overrideIni.Put_Int(cull.Name(), "Culling.VeteranChance", 47);
    cull.Read_INI(overrideIni);
    Check(!cull.Should_Cull(target, nullptr) && !cull.Should_Cull(target, &firer),
        "numeric thresholds are exclusive and a shared zero chance disables elite culling");
    target.Strength = 99;
    Check(cull.Should_Cull(target, nullptr) && Scen->RandomNumber.Diagnostic_State_Hash() == before,
        "certain, impossible and ineligible culls consume no synchronized randomness");
    target.Strength = 400;
    firer.Veterancy.Experience = 1.0f;
    auto expected = Scen->RandomNumber;
    const bool first = expected(1, 100) <= 47;
    const bool second = expected(1, 100) <= 47;
    Check(cull.Should_Cull(target, &firer) == first && cull.Should_Cull(target, &firer) == second &&
        Scen->RandomNumber.Diagnostic_State_Hash() == expected.Diagnostic_State_Hash(),
        "green-state culling makes one synchronized chance roll per eligible hit");
    target.Strength = 99;
    damage = 1;
    cull.Modifier[type.Armor] = 0;
    target.ObjectClass::Take_Damage(damage, 0, &cull);
    Check(target.Strength == 99 && !damage, "an ineffective hit cannot cull a target");
    cull.Modifier[type.Armor] = 1;
    damage = 1;
    // Stop at the health transition, before destruction callbacks on this synthetic unit.
    target.IsActive = false;
    target.ObjectClass::Take_Damage(damage, 0, &cull);
    Check(!target.Strength && damage == 99, "a successful conventional cull deals the remaining health");
    rules.ConditionRed = red;
    rules.ConditionYellow = yellow;
    rules.VeteranArmor = veteranArmor;
}
