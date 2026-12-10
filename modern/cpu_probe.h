// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

namespace CpuProbe {

using Registers = std::array<int, 4>;

struct Identity {
    int baseFamily = 4;
    int baseModel = 0;
    bool mmx = false;
    bool cmov = false;
    std::array<char, 13> vendor{};
};

Identity Decode(const Registers& vendorLeaf, const Registers& featureLeaf);
int Profile_Type(const Identity& identity);

} // namespace CpuProbe
