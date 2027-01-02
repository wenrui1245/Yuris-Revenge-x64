// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
class INIClass;
class SuperWeaponTypeClass;

namespace YR::RuleDiagnostics {
// Only rules reads in an active load participate. Art, settings and unrelated
// INIs can be queried on the same thread while the rules are being applied.
struct Report {
    struct State;
private:
    State* state{};
public:
    Report(const INIClass& rules, const INIClass& map);
    Report(const Report&) = delete;
    ~Report();
    void Finish();
};
struct Layer {
private:
    const INIClass* previous;
public:
    explicit Layer(const INIClass& ini);
    Layer(const Layer&) = delete;
    ~Layer();
};
extern thread_local const INIClass* reading;
void Warn(const INIClass&, const char* section, const char* key, const char* value, const char* reason);
void Missing(const INIClass&, const char* section, const char* key, const char* value, const char* reason);
void Definition(const INIClass&, const char* section, const char* key, const char* value, const char* resolved);
void MissingLabel(const INIClass&, const char* section, const char* key, const char* label);
void Label(const INIClass&, const char* section, const char* key, const char* label);
void Missile(const INIClass&, const SuperWeaponTypeClass&);
void Integer(const INIClass&, const char* section, const char* key, const char* value, bool decimalOnly = false);
void Real(const INIClass&, const char* section, const char* key, const char* value);
void Boolean(const INIClass&, const char* section, const char* key, const char* value);
}
