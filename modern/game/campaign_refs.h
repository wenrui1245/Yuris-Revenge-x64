// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
class CCINIClass;
class HouseClass;
class TriggerTypeClass;

namespace CampaignRefs {
// The table exists only while reading one offline scenario. No asset pointers
// enter a save, and neither the global AI file nor skirmish maps are translated.
struct Table;
class Scope {
    Table *data;
    Table *previous;
public:
    Scope(CCINIClass& map, bool campaign, CCINIClass *overrides = nullptr);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    void Bind();
};
constexpr int Invalid = -0x50000000;
constexpr int SlotBase = -0x40000000;
inline bool IsSlot(int id) { return id <= SlotBase && id > SlotBase - 65536; }
HouseClass *Slot(int id);
HouseClass *Owner(const TriggerTypeClass& type);
bool Trigger(CCINIClass& ini, TriggerTypeClass& type, const char *token);
bool Team(CCINIClass& ini, const char *section, HouseClass *&owner);
int Action(int action, const char *token, int native);
const char *Building(const char *token);
int Event(int event, const char *token, int native);
int Script(CCINIClass& ini, int mission, const char *token, int native);
}
