// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "unit.h"
#include "unittype.h"

namespace YR::Display {
// Only the depth comparison follows the water plane. Screen position,
// selection bars, projectile origins and sinking use the actual height.
inline int HullOffset(const UnitClass& unit) noexcept {
    return unit.DiveDepth>0 && unit.Class && unit.Class->Underwater &&
        !unit.IsSinking && !unit.IsOnBridge && !unit.IsInTransport &&
        !unit.IsFalling && !unit.IsCrashing ? unit.DiveDepth : 0;
}
// The vertical VXL gradient rounds its bottom anchor in thirds. Its
// last rows can tie with the water after a one-pixel movement. Use the
// same per-row slope as the water, keeping the existing foreground test.
inline ZGradientType HullGradient(const UnitClass& unit) {
    return HullOffset(unit) ? ZGRAD_GROUND : unit.Get_Z_Gradient();
}
}
