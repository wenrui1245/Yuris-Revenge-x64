// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

#include "typelist.h"
#include "crc.h"

class CCINIClass;
class AbstractClass;
class AircraftTypeClass;
class AnimTypeClass;
class TechnoTypeClass;
class InfantryTypeClass;
class HouseClass;
class CargoClass;

namespace AresDrop {
using Units = TypeList<TechnoTypeClass const *>;
void ReadUnits(CCINIClass const &ini, char const *section, char const *key, Units &units);
AnimTypeClass const *ReadChute(CCINIClass const &ini, char const *section, AnimTypeClass const *fallback);
AnimTypeClass const *Chute(HouseClass const *owner, TechnoTypeClass const *type);
AircraftTypeClass const *Plane(HouseClass const &owner);

struct Defaults {
    Units Types;
    TypeList<int> Counts;
    AircraftTypeClass const *Aircraft;
    AnimTypeClass const *Animation;
    void Read(CCINIClass const &ini, char const *section);
    void Detach(AbstractClass const *target);
    void CRC(CRCEngine &crc) const;
    HRESULT Save(IStream *stream) const;
    HRESULT Load(IStream *stream);
    void Clear();
};

struct Manifest {
    Units const *Mixed;
    TypeList<InfantryTypeClass const *> const *Infantry;
    TypeList<int> const *Counts;
    int First = 0, Length = -1;
    int Size() const;
    TechnoTypeClass const *At(int index) const;
    bool LoadCargo(HouseClass &owner, CargoClass &cargo) const;
};
Manifest Resolve(HouseClass const &owner, bool american);
bool Send(HouseClass &owner, AbstractClass &target, bool american);
bool Send(HouseClass &owner, AbstractClass &target, AircraftTypeClass const *plane, Manifest const &manifest);
}
