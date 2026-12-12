// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "always.h"
#include "geometry.h"
#include "ares_weapon_options.h"
#include "ccini.h"
#include "crc.h"
#include "filesystem.h"
#include "_rules.h"
#include "rules.h"
#include "mouse.h"
#include "warhead.h"
#include <cstdio>
#include <cstring>

AresCursor const &AresNamedCursor::At(int index)
{
    static constexpr AresCursor empty{};
    return Rule && index >= 0 && index < Rule->MouseCursors.Count() ? Rule->MouseCursors[index].Shape : empty;
}

int AresNamedCursor::Find(RulesClass const &rules, char const *name)
{
    if (!name || !*name) return -1;
    // Name lookup only when a definition or explicit reference is read, never on mouse movement.
    for (int i = 0; i < rules.MouseCursors.Count(); ++i)
        if (!_strnicmp(name, rules.MouseCursors[i].Name, 32)) return i;
    return -1;
}

void AresNamedCursor::ReadAll(RulesClass &rules, CCINIClass const &ini)
{
    // Ares 3.0p1 extras/MouseCursors.txt. Preserve unused native slots for direct indexing.
    static char const *const names[] = {
        "Default", "MoveN", "MoveNE", "MoveE", "MoveSE", "MoveS", "MoveSW",
        "MoveW", "MoveNW", "NoMoveN", "NoMoveNE", "NoMoveE", "NoMoveSE", "NoMoveS",
        "NoMoveSW", "NoMoveW", "NoMoveNW", "Select", "Move", "NoMove", "Attack",
        "AttackOutOfRange", "", "DesolatorDeploy", "", "Enter", "NoEnter", "Deploy",
        "NoDeploy", "", "Sell", "SellUnit", "NoSell", "Repair", "EngineerRepair",
        "NoRepair", "", "Disguise", "IvanBomb", "MindControl", "RemoveSquid", "Crush",
        "SpyTech", "SpyPower", "", "GIDeploy", "", "Paradrop", "",
        "", "LightningStorm", "Detonate", "Demolish", "Nuke", "", "Power",
        "", "IronCurtain", "Chronosphere", "Disarm", "Disallowed", "Scroll", "ScrollESW",
        "ScrollSW", "ScrollNSW", "ScrollNW", "ScrollNEW", "ScrollNE", "ScrollNES", "ScrollES",
        "", "AttackMove", "", "InfantryAbsorb", "NoMindControl", "", "",
        "", "Beacon", "ForceShield", "NoForceShield", "GeneticMutator", "AirStrike", "PsychicDominator",
        "PsychicReveal", "SpyPlane", "Tote", "EngineerDamage", "TogglePower", "NoTogglePower", "InfantryHeal",
        "UnitRepair", "TakeVehicle", "Sabotage", "RepairTrench",
    };
    static_assert(sizeof(names) / sizeof(*names) == RepairTrench + 1);
    static constexpr int aliases[] = {54, 51, 55, 60, -1, 33, 25, 25, 33};
    auto &table = rules.MouseCursors;
    if (!table.Count()) {
        if (!table.Resize(RepairTrench + 1)) return;
        for (int i = 0; i <= RepairTrench; ++i) {
            AresNamedCursor entry{};
            std::strcpy(entry.Name, names[i]);
            const int source = i < Tote ? i : aliases[i - Tote];
            entry.Shape = source < 0 ? AresCursor{355, 1, 0, -1, -1, 12345, 12345}
                : MouseClass::Stock_Cursor(source);
            if (!table.Add(entry)) { table.Clear(); return; }
        }
    }
    if (table.Count() <= RepairTrench) return;
    if (auto *section = ini.Find_Section("MouseCursors")) {
        for (auto *p = section->EntryList.First(); p && p->Is_Valid(); p = p->Next()) {
            if (!p->Entry || !*p->Entry || std::strlen(p->Entry) > 31) continue;
            int id = Find(rules, p->Entry);
            if (!id) continue; // Default cannot be changed.
            AresCursor shape{};
            shape.Read(ini, p->Entry);
            if (shape.Count <= 0 || shape.Frame < 0 || shape.Rate < 0) continue;
            if (id < 0) {
                AresNamedCursor entry{};
                std::strcpy(entry.Name, p->Entry);
                id = table.Count();
                if (!table.Add(entry)) return;
            }
            table[id].Shape = shape;
            table[id].Changed = true;
        }
    }
    rules.TakeVehicle = table[TakeVehicle].Shape;
    rules.EngineerDamageCursor = table[EngineerDamage].Shape;
}

void AresCursorRef::Read(CCINIClass const &ini, char const *name)
{
    if (!Rule) return;
    if (!Rule->MouseCursors.Count()) AresNamedCursor::ReadAll(*Rule, ini);
    Id = AresNamedCursor::Find(*Rule, name) + 1;
}

void AresCursorRef::ReadKey(CCINIClass const &ini, char const *section, char const *key)
{
    char name[64];
    if (ini.Get_String(section, key, "", name, sizeof(name))) Read(ini, name);
}

void AresActionCursors::Read(CCINIClass const &ini, char const *section, bool building)
{
    Move.ReadKey(ini, section, "Cursor.Move");
    NoMove.ReadKey(ini, section, "Cursor.NoMove");
    Deploy.ReadKey(ini, section, "Cursor.Deploy");
    NoDeploy.ReadKey(ini, section, "Cursor.NoDeploy");
    Enter.ReadKey(ini, section, "Cursor.Enter");
    NoEnter.ReadKey(ini, section, "Cursor.NoEnter");
    if (building) Spy.ReadKey(ini, section, "Cursor.Spy");
}

void AresCursor::Read(CCINIClass const &ini, char const *name)
{
    char value[180], x[16] = {}, y[16] = {};
    if (!ini.Get_String("MouseCursors", name, "", value, sizeof(value))) return;
    AresCursor c{0, 1, 0, -1, -1, 0, 0};
    if (std::sscanf(value, "%d ,%d ,%d ,%d ,%d , %15[^, ] , %15s",
        &c.Frame, &c.Count, &c.Rate, &c.Mini, &c.MiniCount, x, y) < 1) return;
    c.X = !_stricmp(x, "Center") ? 12345 : !_stricmp(x, "Right") ? 54321 : 0;
    c.Y = !_stricmp(y, "Middle") ? 12345 : !_stricmp(y, "Bottom") ? 54321 : 0;
    *this = c;
}

void AresCursor::ReadKey(CCINIClass const &ini, char const *section, char const *key)
{
    char name[80];
    if (ini.Get_String(section, key, "", name, sizeof(name))) {
        *this = {};
        Read(ini, name);
    } else if (!Count) {
        Read(ini, key + sizeof("Cursor.") - 1);
    }
}

bool AresCursor::Fits(int frames, bool miniMode) const
{
    if (frames <= 0 || Rate < 0 || Frame < 0 || Count <= 0 || Frame > frames - Count) return false;
    if (!miniMode) return true;
    const int count = MiniCount == -1 ? 1 : MiniCount;
    return Mini >= 0 && count > 0 && Mini <= frames - count;
}

void AresIvan::Read(CCINIClass const &ini, char const *name)
{
    char text[80];
    if (ini.Get_String(name, "IvanBomb.Warhead", "", text, sizeof(text)))
        Warhead = WarheadTypeClass::Find_Or_Make(text);
    if (ini.Get_String(name, "IvanBomb.Image", "", text, sizeof(text))) {
        Filename[0] = 0;
        if (std::strlen(text) + 5 <= sizeof(Filename))
            std::snprintf(Filename, sizeof(Filename), "%s.shp", text);
        Reload();
    }
    Delay = ini.Get_Int(name, "IvanBomb.Delay", Delay);
    Damage = ini.Get_Int(name, "IvanBomb.Damage", Damage);
    Rate = ini.Get_Int(name, "IvanBomb.FlickerRate", Rate);
    Attach = ini.Get_VocType(name, "IvanBomb.AttachSound", (VocType)Attach);
    Tick = ini.Get_VocType(name, "IvanBomb.TickingSound", (VocType)Tick);
    Death = ini.Get_Bool(name, "IvanBomb.DeathBomb", Death);
    AlliedDeath = ini.Get_Bool(name, "IvanBomb.DeathBombOnAllies", AlliedDeath);
    TimeManual = ini.Get_Bool(name, "IvanBomb.CanDetonateTimeBomb", TimeManual);
    DeathManual = ini.Get_Bool(name, "IvanBomb.CanDetonateDeathBomb", DeathManual);
    OnSell = ini.Get_Bool(name, "IvanBomb.DetonateOnSell", OnSell);
    Detachable = ini.Get_Bool(name, "IvanBomb.Detachable", Detachable);
    Bridges = ini.Get_Bool(name, "IvanBomb.DestroysBridges", Bridges);
}

void AresIvan::Reload()
{
    Image = Filename[0] ? static_cast<ShapeSet const *>(FileSystem::LoadFile(Filename, false)) : nullptr;
}

void AresIvan::CRC(CRCEngine &crc) const
{
    crc(Warhead ? int(Warhead->Fetch_ID()) : -1);
    crc(Delay); crc(Damage); crc(Death); crc(AlliedDeath);
    crc(TimeManual); crc(DeathManual); crc(OnSell); crc(Detachable); crc(Bridges);
}

int AresIvan::Icon(int count, bool death, int delay, int rate, unsigned elapsed)
{
    if (count <= 1) return 0;
    if (death) return count - 1;
    const unsigned frames = count & ~1;
    const unsigned length = delay > 0 ? delay : 1;
    const unsigned progress = elapsed < length ? elapsed : length - 1;
    const int index = int((static_cast<unsigned long long>(progress) * frames) / length);
    return rate > 0 ? (index & ~1) + int((elapsed / rate) & 1) : index;
}
