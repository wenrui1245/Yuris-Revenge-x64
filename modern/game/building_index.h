// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once
#include <cstdint>
#include "rtti.hh"

class BuildingClass;
class HouseClass;

namespace BuildingIndex {
struct Candidate {
    BuildingClass* Building = nullptr;
    std::uint64_t Token = 0;
    explicit operator bool() const { return Building != nullptr; }
};
void Synchronize(BuildingClass* building);
void Remove(BuildingClass const* building);
void Forget(HouseClass const* owner);
void Clear();
void Rebuild();
bool HasUpgrade(HouseClass const* owner, int type);
std::uint64_t LastToken();
Candidate NextFactory(HouseClass const* owner, RTTIType type, bool naval, std::uint64_t after);
}
