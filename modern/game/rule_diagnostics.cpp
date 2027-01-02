// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "geometry.h"
#include "ccini.h"
#include "suprtype.h"
#include "weapon.h"
#include "_weapon.h"
#include "debug_log.h"
#include "rule_diagnostics.h"
#include <charconv>
#include <cmath>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>

namespace YR::RuleDiagnostics {
thread_local const INIClass* reading{};
static thread_local Report::State* current{};
static constexpr size_t Limit = 256;

struct Report::State {
    const INIClass& rules;
    const INIClass& map;
    std::set<std::string> lines, labels, payloads;
    std::unordered_map<const SuperWeaponTypeClass*,const char*> missiles;
    bool truncated{};

    const char* Source(const INIClass& ini) const {
        return &ini == &rules ? "rules" : &ini == &map ? "map" : "override";
    }
    void Add(std::set<std::string>& group, const char* source, const char* section, const char* key, const char* value, const char* reason) {
        char line[640];
        _snprintf_s(line, _TRUNCATE, "INI warning (%s) [%.96s] %.96s=%.255s -- %s",
            source,section,key,value,reason);
        // Keep a malformed map value on one line. Bound both memory and log size.
        for (char* p = line; *p; ++p) if (static_cast<unsigned char>(*p) < 32) *p = ' ';
        if (group.size() < Limit) group.emplace(line);
        else if (!group.contains(line)) truncated = true;
    }
    void Write() {
        // One check per distinct missile read, after map overrides and implicit
        // weapon declarations. Resolve the shared default once, never per frame.
        int fallback = -2;
        for (auto [type, source] : missiles) {
            if (type->Type != SUPER_MULTI_MISSILE) continue;
            const bool implicit = type->Powers.Payload == -2;
            if (implicit && fallback == -2) fallback = WeaponTypeClass::From_Name("NukePayload");
            const int id = implicit ? fallback : type->Powers.Payload;
            if (implicit && id < 0)
                Add(payloads,source,type->Name(),"Nuke.Payload","NukePayload",
                    "default weapon not registered, add NukePayload to [WeaponTypes]");
            else if (unsigned(id) < unsigned(Weapons.Count())) {
                auto* weapon = Weapons[id];
                if (!weapon->Bullet || !weapon->WarheadPtr)
                    Add(payloads,source,type->Name(),"Nuke.Payload",weapon->Name(),
                        "incomplete weapon, check Projectile and Warhead");
            }
        }
        YR::DebugLog::Section block;
        if (auto* file = block.Open("Rule diagnostics")) {
            for (const auto& line : payloads) std::fprintf(file,"%s\n",line.c_str());
            for (const auto& line : lines) std::fprintf(file,"%s\n",line.c_str());
            for (const auto& line : labels) std::fprintf(file,"%s\n",line.c_str());
            std::fprintf(file,"INI warnings=%zu CSF missing=%zu%s\n",lines.size()+payloads.size(),labels.size(),truncated ? " (limit reached, further warnings omitted)" : "");
        }
    }
};

Report::Report(const INIClass& rules, const INIClass& map) {
    if (YR::DebugLog::enabled && !current) current = state = new State{rules,map};
}
Report::~Report() { Finish(); }
void Report::Finish() {
    if (!state) return;
    current = nullptr;
    state->Write();
    delete state;
    state = nullptr;
}
Layer::Layer(const INIClass& ini) : previous(reading) { reading = current ? &ini : nullptr; }
Layer::~Layer() { reading = previous; }

void Warn(const INIClass& ini, const char* section, const char* key, const char* value, const char* reason) {
    if (reading == &ini && current && value && *value)
        current->Add(current->lines,current->Source(ini),section,key,value,reason);
}
void Missing(const INIClass& ini, const char* section, const char* key, const char* value, const char* reason) {
    if (reading == &ini && _stricmp(value,"none") && _stricmp(value,"<none>"))
        Warn(ini,section,key,value,reason);
}
void MissingLabel(const INIClass& ini, const char* section, const char* key, const char* label) {
    if (reading == &ini && current)
        current->Add(current->labels,current->Source(ini),section,key,label,"CSF missing label");
}
void Definition(const INIClass& ini, const char* section, const char* key, const char* value, const char* resolved) {
    // Type lookup folds case but INI section names are exact. Use the name
    // actually passed to Read_INI, keeping the original token in the warning.
    if (reading != &ini || !current || current->rules.Find_Section(resolved) || current->map.Find_Section(resolved)) return;
    if (&ini != &current->rules && &ini != &current->map && ini.Find_Section(resolved)) return;
    Missing(ini,section,key,value,"no definition section in rules or map");
}
void Missile(const INIClass& ini, const SuperWeaponTypeClass& type) {
    if (reading != &ini || !current || type.Type != SUPER_MULTI_MISSILE) return;
    auto [it,inserted] = current->missiles.try_emplace(&type,current->Source(ini));
    if (!inserted && ini.Is_Present(type.Name(),"Nuke.Payload")) it->second = current->Source(ini);
}

static std::string_view Trim(std::string_view text) {
    const auto start = text.find_first_not_of(" \t");
    if (start == text.npos) return {};
    return text.substr(start,text.find_last_not_of(" \t") - start + 1);
}
template<class T> static bool Number(std::string_view text, T& result, int base = 10) {
    if (text.starts_with('+')) {
        text.remove_prefix(1);
        if (text.starts_with('-')) return false;
    }
    if (text.empty()) return false;
    const char* end = text.data() + text.size();
    std::from_chars_result r;
    if constexpr (std::is_integral_v<T>) r = std::from_chars(text.data(),end,result,base);
    else r = std::from_chars(text.data(),end,result);
    return r.ec == std::errc{} && r.ptr == end;
}
void Integer(const INIClass& ini, const char* section, const char* key, const char* value, bool decimalOnly) {
    auto text = Trim(value);
    if (text.empty()) return;
    // These readers store percentage points as integers. The optional
    // percent suffix has the same meaning as the bare number here.
    if (text.back() == '%' && (!_strnicmp(key,"RelativeDamage.",15) || !_strnicmp(key,"Culling.",8) ||
        (!_strnicmp(key,"Survivor.",9) && _stricmp(key,"Survivor.Pilots")) || !_strnicmp(key,"Crew.",5))) {
        text.remove_suffix(1);
        if (text.empty()) return Warn(ini,section,key,value,"expected integer percentage");
    }
    int dec;
    unsigned hex;
    if (!decimalOnly && (text.front() == '$' || text.back() == 'h' || text.back() == 'H')) {
        if (text.front() == '$') text.remove_prefix(1);
        else text.remove_suffix(1);
        if (text.starts_with("0x") || text.starts_with("0X")) text.remove_prefix(2);
        if (Number(text,hex,16)) return;
    } else if (Number(text,dec)) return;
    Warn(ini,section,key,value,"expected a 32-bit integer");
}
void Real(const INIClass& ini, const char* section, const char* key, const char* value) {
    auto text = Trim(value);
    if (text.empty()) return;
    if (text.back() == '%') text = Trim(text.substr(0,text.size()-1));
    float v;
    if (!Number(text,v) || !std::isfinite(v)) Warn(ini,section,key,value,"expected a finite number or percentage");
}
void Boolean(const INIClass& ini, const char* section, const char* key, const char* value) {
    if (!*value || !_stricmp(value,"yes") || !_stricmp(value,"true") || !_stricmp(value,"no") ||
        !_stricmp(value,"false") || (!value[1] && std::strchr("YyTtNnFf01",value[0]))) return;
    Warn(ini,section,key,value,"expected yes/no, true/false or 1/0 (legacy reader uses first character)");
}
}
