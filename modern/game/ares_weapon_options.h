// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once
class CCINIClass;
class CRCEngine;
class WarheadTypeClass;
class ShapeSet;
class RulesClass;

struct AresCursor {
    int Frame, Count, Rate, Mini, MiniCount, X, Y;
    bool operator==(AresCursor const &) const = default;
    void Read(CCINIClass const &ini, const char *name);
    void ReadKey(CCINIClass const &ini, const char *section, const char *key);
    bool Fits(int frames, bool miniMode) const;
};

struct AresNamedCursor {
    char Name[32];
    AresCursor Shape;
    bool Changed;
    bool operator==(AresNamedCursor const &) const = default;
    enum { Tote = 86, EngineerDamage, TogglePower, NoTogglePower, InfantryHeal, UnitRepair, TakeVehicle, Sabotage, RepairTrench };
    static void ReadAll(RulesClass &rules, CCINIClass const &ini);
    static int Find(RulesClass const &rules, char const *name);
    static AresCursor const &At(int index);
};

// One-based table references. Zero inherits the action's ordinary cursor.
struct AresCursorRef {
    int Id;
    void Read(CCINIClass const &ini, char const *name);
    void ReadKey(CCINIClass const &ini, char const *section, char const *key);
    operator AresCursor const &() const { return AresNamedCursor::At(Id - 1); }
};

struct AresActionCursors {
    AresCursorRef Move, NoMove, Deploy, NoDeploy, Enter, NoEnter, Spy;
    void Read(CCINIClass const &ini, char const *section, bool building);
};

struct AresIvan {
    WarheadTypeClass const *Warhead;
    ShapeSet const *Image;
    char Filename[64];
    int Delay, Damage, Attach, Tick, Rate;
    bool Death, AlliedDeath, TimeManual, DeathManual, OnSell, Detachable, Bridges;

    void Read(CCINIClass const &ini, char const *name);
    void Reload();
    void CRC(CRCEngine &crc) const;
    static int Icon(int count, bool death, int delay, int rate, unsigned elapsed);
};
