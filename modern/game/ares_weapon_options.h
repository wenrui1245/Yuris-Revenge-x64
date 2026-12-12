// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once
class CCINIClass;
class CRCEngine;
class WarheadTypeClass;
class ShapeSet;

struct AresCursor {
    int Frame, Count, Rate, Mini, MiniCount, X, Y;
    void Read(CCINIClass const &ini, const char *name);
    void ReadKey(CCINIClass const &ini, const char *section, const char *key);
    bool Fits(int frames, bool miniMode) const;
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
