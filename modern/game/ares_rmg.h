// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once
#include "ccini.h"
#include "builtype.h"
#include "infatype.h"
#include "unittype.h"
#include "globals.h"
#include <vector>

namespace AresRMG {
// Resolve once after each map initialization. Store indices, not objects from
// a previous preview. Duplicate names retain their configured relative weight.
struct Roster {
    struct Mobile { int Index; bool Infantry; };
    std::vector<int> Structures;
    std::vector<Mobile> Units;

    void Read(CCINIClass const &ini) {
        Structures.clear();
        Units.clear();
        auto list = [&](const char *key, const char *defaults, auto append) {
            char buffer[8192];
            ini.Get_String("Urban", key, defaults, buffer, sizeof(buffer));
            char *context = nullptr;
            constexpr const char *delimiters = ", \t\r\n";
            for (char *id = strtok_s(buffer, delimiters, &context); id;
                 id = strtok_s(nullptr, delimiters, &context)) {
                if (_stricmp(id, "<none>") && _stricmp(id, "none")) append(id);
            }
        };
        list("Structures", "CABUNK01,CABUNK02,CAARMY01,CAARMY02,CAARMY03,CAARMY04,CACHIG03,CANEWY01,CANEWY14,CANWY09,CANWY26,CANWY25,CATEXS07", [&](const char *name) {
            const int i = BuildingTypeClass::From_Name(name);
            if (i >= 0 && i < BuildingTypes.Count()) Structures.push_back(i);
        });
        list("Infantry", "CIV1,CIV2,CIV3,CIVA,CIVB,CIVC", [&](const char *name) {
            const int i = InfantryTypeClass::From_Name(name);
            if (i >= 0 && i < InfantryTypes.Count()) Units.push_back({i, true});
        });
        list("Vehicles", "TRUCKA,TRUCKB,COP,EUROC,SUVW,SUVB,FTRK,AMBU", [&](const char *name) {
            const int i = UnitTypeClass::From_Name(name);
            if (i >= 0 && i < UnitTypes.Count()) Units.push_back({i, false});
        });
    }
    const BuildingTypeClass *Building(size_t index) const {
        if (index >= Structures.size()) return nullptr;
        const int id = Structures[index];
        return id >= 0 && id < BuildingTypes.Count() ? BuildingTypes[id] : nullptr;
    }
    const TechnoTypeClass *Unit(size_t index) const {
        if (index >= Units.size()) return nullptr;
        const auto slot = Units[index];
        if (slot.Index < 0) return nullptr;
        if (slot.Infantry) return slot.Index < InfantryTypes.Count() ? InfantryTypes[slot.Index] : nullptr;
        return slot.Index < UnitTypes.Count() ? UnitTypes[slot.Index] : nullptr;
    }
};
}
