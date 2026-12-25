// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/campaign_refs.h"
#include "_weapon.h"
#include "vanimtype.h"
#include "script.h"
#include "tmission.hh"

static void CampaignReferenceChecks()
{
    using namespace CampaignRefs;
    CCINIClass map, config;
    HouseTypeClass shared("CRShared"), power("CRPower");
    HouseClass other(&shared), player(&shared), grid(&power);
    other.IniName = "CRBlue";
    player.IniName = "CRRed";
    grid.IniName = "CRGrid";
    AnimTypeClass arrow("CRArrow");
    WeaponTypeClass gun("CRGun");
    VoxelAnimTypeClass debris("CRDebris");
    SuperWeaponTypeClass super("CRSuper");

    map.Put_String("Basic", "ReferenceProfile", "YR");
    map.Put_String("Houses", "42", "CRBlue");
    map.Put_String("Houses", "9", "CRRed");
    map.Put_String("Houses", "1", "CRGrid");
    map.Put_String("CRRed", "Country", "Russians");
    map.Put_String("CRBlue", "Country", "French");
    map.Put_String("CRGrid", "Country", "CRPower");
    map.Put_String("Countries", "0", "Americans");
    map.Put_String("Countries", "22", "CRPower");
    map.Put_String("CRPower", "ParentCountry", "French");
    config.Put_String("YR.Countries", "French", "CRShared");
    config.Put_String("YR.Countries", "Russians", "CRShared");
    config.Put_String("YR.Animations", "ARRWSE", "CRArrow");
    config.Put_String("YR.Weapons", "OilExplosion", "CRGun");
    TriggerTypeClass type("CRTrigger");
    int saved = -1;
    {
        Scope scope(map, true, &config);
        scope.Bind();
        char buf[64]{};
        map.Get_String("CRPower", "ParentCountry", "", buf, sizeof(buf));
        Check(!strcmp(buf, "CRShared"), "campaign aliases also bind the parent of a map country");
        map.Get_String("CRRed", "Country", "", buf, sizeof(buf));
        Check(!strcmp(buf, "CRShared") && Slot(Action(14, "8", 8)) == &player &&
            Slot(Action(36, "2", 2)) == &other, "campaign two countries sharing one type retain distinct orders");
        Check(Slot(Action(38, "14", 14)) == &grid, "campaign map extension follows the original registry without duplicates");
        Check(Action(14, "@Country:CRShared", 0) == Invalid &&
            Action(14, "@House:missing", 0) == Invalid, "campaign missing or ambiguous owner never defaults to slot zero");
        Check(Slot(Action(37, "@house:crred", 0)) == &player && Slot(Action(1, "@Country:French", 0)) == &other,
            "campaign explicit house and country select different instances");
        Check(Action(14, "-1", -1) == -1 && Action(14, "8997", 8997) == 8997 &&
            Action(14, "4475", 4475) == 4475 && Action(28, "8", 8) == 8, "campaign reserved and unrelated numeric operands survive");
        TriggerTypeClass alias("CRAlias");
        Check(Trigger(map,alias,"CRGrid") && Owner(alias)==&grid && Action(14,"@Country:CRGrid",0)==Invalid,
            "campaign accepts legacy house names only when no matching country exists");
        Check(Event(TEVENT_ATTACKED_BY,"8",8)==8 && Slot(Event(TEVENT_ATTACKED_BY,"@House:CRGrid",0))==&grid,
            "campaign attacked-by keeps numeric house indices and supports explicit names");
        Check(Building("@Building:GAPOWR") && !strcmp(Building("@Building:GAPOWR"),"GAPOWR") &&
            !Building("@Anim:GAPOWR"), "campaign building references reject the wrong category");
        map.Put_String("Triggers", "CRTrigger", "Russians,<none>,test,0,1,1,1,0");
        map.Put_String("Actions", "CRTrigger", "3,14,0,8,0,0,0,0,A,41,0,483,0,0,0,0,B,42,0,13,0,0,0,0,C");
        map.Put_String("Events", "CRTrigger", "1,1,0,@House:CRRed");
        bool ok = type.Read_INI(map);
        auto *a = type.FirstAction;
        Check(ok && Owner(type) == &player && type.FirstEvent && Slot(type.FirstEvent->Data.Value) == &player &&
            a && Slot(a->Data.Value) == &player, "campaign trigger, event and action use the same exact house");
        Check(a && a->Next && a->Next->Next && AnimTypes.ID(&arrow) == a->Next->Data.Value &&
            Weapons.ID(&gun) == a->Next->Next->Data.Value, "campaign stock action IDs resolve through configured asset aliases");
        saved = a ? a->Data.Value : -1;
        Check(Action(41,"@Anim:CRArrow",0) == AnimTypes.ID(&arrow) &&
            Action(42,"@Weapon:CRGun",0) == Weapons.ID(&gun) &&
            Action(43,"@VoxelAnim:CRDebris",0) == VoxelAnimTypes.ID(&debris) &&
            Action(33,"@SuperWeapon:CRSuper",0) == SuperWeaponTypes.ID(&super),
            "campaign typed asset operands respect each registry");
        Check(Action(41,"@Weapon:CRGun",0) == Invalid && Action(42,"@Weapon:missing",0) == Invalid,
            "campaign wrong category and unknown asset are inert");
        map.Put_String("CRTeam","House","@House:CRRed");
        TaskForceClass force("CRForce");
        ScriptTypeClass script("CRScript");
        map.Put_String("CRTeam","Script","CRScript");
        map.Put_String("CRTeam","TaskForce","CRForce");
        TeamTypeClass team("CRTeam");
        bool read=team.Read_INI(map);
        Check(read && team.House == &player, "campaign TeamType binds a named instance directly");
        sprintf(buf,"%d,8",int(TMISSION_CHANGE_HOUSE));
        map.Put_String("CRScript","0",buf);
        sprintf(buf,"%d,%d",int(TMISSION_PLAY_ANIM), (3<<16) | 483);
        map.Put_String("CRScript","1",buf);
        Check(script.Read_INI(map) && script.MissionCount == 2 &&
            Slot(script.MissionList[0].Data.Value) == &player && script.MissionList[1].Data.ALoops == 3 &&
            script.MissionList[1].Data.AType == AnimTypes.ID(&arrow), "campaign scripts retain animation repeat count and house identity");
        CCINIClass global;
        Check(Script(global,TMISSION_CHANGE_HOUSE,"8",8) == 8, "campaign leaves global AI scripts alone");
        Scope disabled(map,false);
        Check(Action(14,"8",8) == 8, "non-campaign never uses the campaign profile");
    }
    Check(Owner(type) == &player && Slot(saved) == &player && Action(14,"8",8) == 8,
        "campaign owner survives table disposal without leaking mappings to later sessions");
    {
        CCINIClass mapRA2;
        mapRA2.Put_String("Basic","ReferenceProfile","RA2");
        mapRA2.Put_String("Countries","0","CRPower");
        Scope ra2(mapRA2,true,&config);
        ra2.Bind();
        Check(Slot(Action(14,"13",13)) == &grid, "campaign RA2 local country slots exclude YuriCountry");
    }
    {
        CCINIClass custom;
        custom.Put_String("Basic","ReferenceProfile","CR");
        config.Put_String("CR.CountrySlots","101","@House:CRRed");
        config.Put_String("CR.Houses","CRShared","CRBlue");
        config.Put_String("CR.Animations","987","CRArrow");
        Scope mod(custom,true,&config);
        mod.Bind();
        TriggerTypeClass test("CRCustom");
        Check(Trigger(custom,test,"CRShared") && Owner(test)==&other &&
            Slot(Action(14,"101",101))==&player && Action(41,"987",987)==AnimTypes.ID(&arrow),
            "campaign explicit custom slots and house disambiguation work independently");
    }
    CCINIClass plain;
    plain.Put_String("Basic","ReferenceProfile","Native");
    Scope native(plain,true,&config);
    native.Bind();
    Check(Action(41,"483",483) == 483 && Action(14,"8",8) == 8 && Slot(Action(14,"@House:CRRed",0)) == &player,
        "native numeric references unchanged while explicit IDs remain available");
    TActionClass bad;
    for (int id : {41,42,43}) {
        bad.Action = TActionType(id);
        bad.Data.Value = INT_MAX;
        Check(!bad(nullptr,nullptr,nullptr,CELL_NONE), "campaign invalid effect index rejected before array access");
    }
}
