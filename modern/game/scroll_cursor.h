// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace GameInput {
inline MouseType ScrollCursor(FacingType direction, bool allowed) noexcept
{
    if (direction < FACING_FIRST || direction >= FACING_COUNT) return MOUSE_NORMAL;
    return MouseType(int(allowed ? MOUSE_N : MOUSE_NO_N) + int(direction));
}
}
