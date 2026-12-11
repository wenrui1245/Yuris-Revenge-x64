// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "terrain/dx11_tile.h"

namespace YR::Display {

// Scene commands can cover an entire rectangle or a single opaque span per row.
template<class FirstRow, class SecondRow>
constexpr bool Scene_Coverage_Overlaps(TerrainRect first, const FirstRow* firstRows,
    TerrainRect second, const SecondRow* secondRows)
{
    if (first.width <= 0 || first.height <= 0 || second.width <= 0 || second.height <= 0 ||
        first.x >= second.x + second.width || second.x >= first.x + first.width) return false;

    const int top = (std::max)(first.y, second.y);
    const int bottom = (std::min)(first.y + first.height, second.y + second.height);
    if (top >= bottom) return false;
    if (!firstRows && !secondRows) return true;

    for (int y = top; y < bottom; ++y) {
        const auto* firstRow = firstRows ? firstRows + (y - first.y) : nullptr;
        const auto* secondRow = secondRows ? secondRows + (y - second.y) : nullptr;
        const int firstCount = firstRow ? static_cast<int>(firstRow->pixelCount) : first.width;
        const int secondCount = secondRow ? static_cast<int>(secondRow->pixelCount) : second.width;
        if (!firstCount || !secondCount) continue;
        const int left = first.x + (firstRow ? static_cast<int>(firstRow->firstColumn) : 0);
        const int otherLeft = second.x + (secondRow ? static_cast<int>(secondRow->firstColumn) : 0);
        if (left < otherLeft + secondCount && otherLeft < left + firstCount) return true;
    }
    return false;
}

} // namespace YR::Display
