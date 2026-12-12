// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

#include "ares_factories.h"

class AbstractClass;
class CCINIClass;
class CargoClass;
class CRCEngine;
class TechnoClass;
class TechnoTypeClass;

namespace AresPayload {
struct Boarding {
    AresFactories::Mask Allowed, Disallowed;
    Boarding() = default;
    explicit Boarding(NoInitClass const &x) : Allowed(x), Disallowed(x) {}
    bool Permits(TechnoTypeClass const *candidate) const;
    void Read(CCINIClass const &ini, char const *section);
    HRESULT Load(IStream *stream);
    HRESULT Save(IStream *stream) const;
};

struct SelfHeal {
    int Interval, CombatDelay;
    int Amount[3];
    double Limit[3];
    void Read(CCINIClass const &ini, char const *section);
    static int Frames(double minutes);
};

struct Manifest {
    TypeList<TechnoTypeClass const *> Types;
    TypeList<int> Counts;
    Manifest() = default;
    explicit Manifest(NoInitClass const &x) : Types(x), Counts(x) {}
    void Read(CCINIClass const &ini, TechnoTypeClass const &type);
    void Detach(AbstractClass const *target);
    void Apply(TechnoClass &host) const;
    void CRC(CRCEngine &crc) const;
    HRESULT Load(IStream *stream);
    HRESULT Save(IStream *stream) const;
};
}
