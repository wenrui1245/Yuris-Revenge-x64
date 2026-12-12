// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

#include "typelist.h"

class AbstractClass;
class CCINIClass;
class CRCEngine;
class TechnoClass;
class TechnoTypeClass;

namespace AresPayload {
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
