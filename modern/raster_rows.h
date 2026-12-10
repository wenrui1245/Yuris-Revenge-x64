// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace Raster {

inline void FillHicolorRows(void* buffer, int pitch, int width, int height, std::uint16_t color)
{
    auto* bytes = static_cast<unsigned char*>(buffer);
    for (int y = 0; y < height; ++y) {
        auto* row = bytes + static_cast<std::ptrdiff_t>(y) * pitch;
        if (reinterpret_cast<std::uintptr_t>(row) % alignof(std::uint16_t) == 0) {
            std::fill_n(reinterpret_cast<std::uint16_t*>(row), width, color);
        } else {
            for (int x = 0; x < width; ++x) {
                std::memcpy(row + x * sizeof(color), &color, sizeof(color));
            }
        }
    }
}

} // namespace Raster
