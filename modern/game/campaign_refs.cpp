// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "game/campaign_refs.h"
#include "game/debug_log.h"
#include "geometry.h"
#include "globals.h"
#include "_weapon.h"
#include "ccfile.h"
#include "ccini.h"
#include "house.h"
#include "houstype.h"
#include "trigtype.h"
#include "tevent.h"
#include "animtype.h"
#include "suprtype.h"
#include "vanimtype.h"
#include "weapon.h"
#include "tmission.h"
#include "tmission.hh"
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace CampaignRefs {
using Text = std::string;
using Index = std::unordered_map<Text, int>;
static thread_local Table *active;

static Text Key(Text s)
{
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return s;
}

static Text Read(CCINIClass& ini, const char *section, const char *key)
{
    // INIClass::Find_Entry caches by section pointer identity. Generated
    // profile names can reuse the same stack address between lookups.
    auto *block = ini.Find_Section(section);
    auto *entry = block ? block->Find_Entry(key) : nullptr;
    if (!entry || !entry->Value) return {};
    Text value = entry->Value;
    const auto begin = value.find_first_not_of(" \t");
    return begin == Text::npos ? Text{} : value.substr(begin, value.find_last_not_of(" \t") - begin + 1);
}

static bool OriginalYR(unsigned id)
{
    // CCINIClass::Get_Unique_ID, computed from the parsed mission, never its filename.
    switch (id) {
    case 0x72875b51: case 0x828a62af: case 0x38147917: case 0x23dc2b17:
    case 0xdcc3040d: case 0xd914abba: case 0xbd9a3a65: case 0x56455477:
    case 0x5bdb269d: case 0xb18d8ac0: case 0x31ac9379: case 0x36401179:
    case 0xbb240c3b: case 0xa44584b5: return true;
    default: return false;
    }
}

static int Reject(const char *kind, const char *token)
{
    YR::DebugLog::Write("campaign: missing, ambiguous or invalid %s '%s'", kind, token);
    return Invalid;
}

static void Add(Index& index, const Text& name, int slot)
{
    if (name.empty()) return;
    auto pair = index.emplace(Key(name), slot);
    if (!pair.second && pair.first->second != slot) pair.first->second = Invalid;
}

struct Table {
    CCINIClass& map;
    CCINIClass local;
    CCINIClass& config;
    Text profile;
    std::vector<Text> countries;
    std::unordered_map<Text, Text> origins;
    Index names, original, mapped;
    std::unordered_map<Text, Index> assets;

    Text Option(const char *group, const Text& name)
    {
        if (profile.empty()) return {};
        return Read(config, (profile + "." + group).c_str(), name.c_str());
    }

    Table(CCINIClass& ini, CCINIClass *overrides) :
        map(ini), config(overrides ? *overrides : local)
    {
        profile = Read(ini, "Basic", "ReferenceProfile");
        if (profile.empty() && OriginalYR(unsigned(ini.Get_Unique_ID()))) profile = "YR";
        if (profile.empty() || Key(profile) == "native") {
            profile.clear();
            return;
        }
        if (!overrides) {
            CCFileClass file("CampaignCompatibility.ini");
            if (file.Is_Available()) local.Load(file, false);
        }
        YR::DebugLog::Write("campaign: reference profile %s", profile.c_str());
        const bool yr = Key(profile) == "yr";
        if (yr || Key(profile) == "ra2") {
            countries = {"Americans","Alliance","French","Germans","British",
                "Africans","Arabs","Confederation","Russians"};
            if (yr) countries.emplace_back("YuriCountry");
            countries.insert(countries.end(), {"GDI","Nod","Neutral","Special"});
        }
        // A map's countries append to its ORIGINAL registry. Local keys
        // frequently restart at zero. Registering an existing ID adds no slot.
        Index known;
        for (const auto& name : countries) known.emplace(Key(name), 0);
        if (auto *section = ini.Find_Section("Countries")) {
            for (auto *e = section->EntryList.First(); e && e->Is_Valid(); e = e->Next()) {
                if (!e->Value || !*e->Value) continue;
                if (known.emplace(Key(e->Value), 0).second) countries.emplace_back(e->Value);
                Rename(e->Value, "ParentCountry");
            }
        }
        if (auto *section = ini.Find_Section("Houses")) {
            for (auto *e = section->EntryList.First(); e && e->Is_Valid(); e = e->Next()) {
                if (!e->Value || !*e->Value) continue;
                origins.emplace(Key(e->Value), Read(ini, e->Value, "Country"));
                Rename(e->Value, "Country");
            }
        }
    }

    void Rename(const char *section, const char *key)
    {
        const auto name = Read(map, section, key);
        if (name.empty()) return;
        const auto dest = Option("Countries", name);
        if (!dest.empty()) map.Put_String(section, key, dest.c_str());
    }

    void Bind()
    {
        for (int i = 0; i < Houses.Count(); ++i) {
            auto *h = Houses[i];
            if (!h || !h->Class) continue;
            const char *name = h->IniName;
            Add(names, name, i);
            Add(mapped, h->Class->Name(), i);
            const auto it = origins.find(Key(name));
            Add(original, it == origins.end() ? Text(h->Class->Name()) : it->second, i);
        }
    }

    int Lookup(const Text& name, bool house)
    {
        const auto key = Key(name);
        auto& index = house ? names : original;
        const auto it = index.find(key);
        if (it != index.end()) return it->second;
        if (!house) {
            const auto dest = Option("Countries", name);
            const auto match = mapped.find(dest.empty() ? key : Key(dest));
            if (match != mapped.end()) return match->second;
        }
        return Invalid;
    }

    int Named(const Text& name, bool legacy)
    {
        const auto key = Key(name);
        int slot = Invalid;
        if (key.starts_with("@house:")) slot = Lookup(name.substr(7), true);
        else if (key.starts_with("@country:")) slot = Lookup(name.substr(9), false);
        else if (legacy && !name.empty() && name[0] != '@') {
            const auto overrideName = Option("Houses", name);
            slot = overrideName.empty() ? Lookup(name, false) : Lookup(overrideName, true);
            // ALL04 uses Arabs as a house name but its country is YuriCountry2.
            // Never turn an ambiguous country or a broken override into a name hit.
            if (slot == Invalid && overrideName.empty() && !original.contains(key) &&
                !mapped.contains(key) && Option("Countries", name).empty())
                slot = Lookup(name, true);
        }
        if (slot < 0 || slot >= 65536) return Reject("house", name.c_str());
        return SlotBase - slot;
    }

    int HouseOperand(const char *text, int native)
    {
        if (*text == '@') return Named(text, false);
        if (IsSlot(native)) return Reject("reserved house index", text);
        if (profile.empty() || native < 0 || (native >= 4475 && native <= 4482) || native == 8997) return native;
        const auto name = Option("CountrySlots", std::to_string(native));
        if (!name.empty()) return Named(name, true);
        if (unsigned(native) < countries.size()) return Named(countries[native], true);
        return Reject("country slot", text);
    }

    template<class List>
    int Asset(const char *kind, const char *group, const char *text, int native, List& list)
    {
        Text name;
        if (*text == '@') {
            const Text prefix = Text("@") + kind + ":";
            if (_strnicmp(text, prefix.c_str(), prefix.size())) return Reject(kind, text);
            name = text + prefix.size();
        } else {
            if (native < 0 || profile.empty()) return native;
            name = Option(group, std::to_string(native));
            if (name.empty() && Key(profile) == "yr") {
                if (!strcmp(group, "Weapons")) {
                    if (native == 13) name = "OilExplosion";
                    if (native == 50) name = "120mmE";
                } else if (!strcmp(group, "Animations")) {
                    if (native == 483) name = "ARRWSE";
                    if (native == 480) name = "ARRWNW";
                    if (native == 254) name = "WAKE2";
                }
            }
            if (name.empty()) return native;
        }
        if (name.empty()) return Reject(kind, text);
        auto alias = Option(group, name);
        if (!alias.empty()) name = alias;
        // Lazy, once per asset category. No registry traversal when triggers fire.
        auto entry = assets.try_emplace(group);
        auto& ids = entry.first->second;
        if (entry.second) {
            ids.reserve(list.Count());
            for (int i=0; i<list.Count(); ++i) if (list[i]) Add(ids, list[i]->Name(), i);
        }
        const auto it = ids.find(Key(name));
        if (it == ids.end() || it->second < 0) return Reject(kind, name.c_str());
        return it->second;
    }
};

Scope::Scope(CCINIClass& ini, bool campaign, CCINIClass *overrides) :
    data(campaign ? new Table(ini, overrides) : nullptr), previous(active)
{
    active = data;
}

Scope::~Scope()
{
    active = previous;
    delete data;
}

void Scope::Bind() { if (data) data->Bind(); }

HouseClass *Slot(int id)
{
    if (!IsSlot(id)) return nullptr;
    const int i = SlotBase - id;
    return i < Houses.Count() ? Houses[i] : nullptr;
}

HouseClass *Owner(const TriggerTypeClass& type)
{
    if (type.CampaignOwner != -1) return Slot(type.CampaignOwner);
    return type.House ? HouseClass::FindByCountryIndex(type.House->HeapID) : nullptr;
}

bool Trigger(CCINIClass& ini, TriggerTypeClass& type, const char *token)
{
    type.CampaignOwner = -1;
    if (!active || &ini != &active->map || !token || !_stricmp(token, "<none>")) return false;
    if (active->profile.empty() && *token != '@') return false;
    type.CampaignOwner = active->Named(token, true);
    const auto *h = Slot(type.CampaignOwner);
    type.House = h ? h->Class : nullptr;
    // Some original triggers use a registered country with no live house
    // solely as a label for unowned actions. Preserve that legacy case.
    if (!h && *token != '@' && !active->original.contains(Key(token)) &&
        active->Option("Houses", token).empty()) {
        const int country = HouseTypeClass::From_Name(token);
        if (unsigned(country) < unsigned(HouseTypes.Count())) {
            type.House = HouseTypes[country];
            type.CampaignOwner = -1;
        }
    }
    return true;
}

bool Team(CCINIClass& ini, const char *section, HouseClass *&owner)
{
    if (!active || &ini != &active->map) return false;
    const auto token = Read(ini, section, "House");
    if (token.empty() || token.front() == '<' || (active->profile.empty() && token.front() != '@')) return false;
    owner = Slot(active->Named(token, true));
    return true;
}

static bool HouseAction(int id)
{
    switch (id) {
    case 1: case 2: case 3: case 6: case 9: case 13: case 14: case 36:
    case 37: case 38: case 74: case 75: case 113: case 119: case 120:
    case 121: case 122: case 123: case 124: case 126: case 130: return true;
    default: return false;
    }
}

int Action(int action, const char *token, int native)
{
    if (!active) return token && *token == '@' ? Invalid : native;
    if (!token) return Invalid;
    if (HouseAction(action)) return active->HouseOperand(token, native);
    switch (action) {
    case 41: return active->Asset("Anim", "Animations", token, native, AnimTypes);
    case 42: return active->Asset("Weapon", "Weapons", token, native, Weapons);
    case 43: return active->Asset("VoxelAnim", "VoxelAnims", token, native, VoxelAnimTypes);
    case 33: case 34: case 129: case 132: case 133: case 134:
        return active->Asset("SuperWeapon", "SuperWeapons", token, native, SuperWeaponTypes);
    default: return *token == '@' ? Reject("action operand", token) : native;
    }
}

int Event(int event, const char *token, int native)
{
    if (!active || !token) return token && *token == '@' ? Invalid : native;
    // Attacked By compares the live house index, unlike country-based events.
    if (event == TEVENT_ATTACKED_BY && *token != '@') return IsSlot(native) ? Invalid : native;
    return active->HouseOperand(token, native);
}

const char *Building(const char *token)
{
    if (!token || *token != '@') return token;
    if (!active || _strnicmp(token, "@Building:", 10) || !token[10] || strlen(token+10) >= 24) {
        Reject("building", token);
        return nullptr;
    }
    return token + 10;
}

int Script(CCINIClass& ini, int mission, const char *token, int native)
{
    if (!active || &active->map != &ini) return native;
    if (mission == TMISSION_CHANGE_HOUSE) return active->HouseOperand(token, native);
    if (mission == TMISSION_PLAY_ANIM) {
        const int id = active->Asset("Anim", "Animations", token, native & 0xffff, AnimTypes);
        // Animation and loop count share one word.
        return (native & ~0xffff) | (unsigned(id) < 65535 ? id : 0xffff);
    }
    return native;
}
}
