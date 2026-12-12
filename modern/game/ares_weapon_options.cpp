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
#include "warhead.h"
#include <cstdio>
#include <cstring>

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
    if (Rate < 0 || Frame < 0 || Count <= 0 || Frame > frames - Count) return false;
    return !miniMode || Mini == -1 || (Mini >= 0 && MiniCount > 0 && Mini <= frames - MiniCount);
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
