// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "geometry.h"
#include "rect.h"

namespace YR::Game {
// These three network-map sentinel cells are deliberately omitted by SpySat.
// Gap creation, removal and reshrouding must omit the same cells.
inline bool Is_SpySat_Border_Cell(Cell const &cell, Rect const &map)
{
    return (cell.X == 7 && cell.Y == map.Width + 5) ||
        (cell.X == 13 && cell.Y == map.Width + 11) ||
        (cell.X == map.Height + 13 && cell.Y == map.Width + map.Height - 15);
}
}
