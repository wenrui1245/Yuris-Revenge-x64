// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>

#include <algorithm>
#include <cstdint>

namespace WindowPresentation {

inline RECT Fit_Viewport(SIZE client, SIZE logical, bool allowUpscale = true)
{
    if (client.cx <= 0 || client.cy <= 0 || logical.cx <= 0 || logical.cy <= 0) return {};
    if (!allowUpscale && logical.cx <= client.cx && logical.cy <= client.cy) {
        const LONG x = (client.cx - logical.cx) / 2, y = (client.cy - logical.cy) / 2;
        return {x, y, x + logical.cx, y + logical.cy};
    }

    const auto wide = static_cast<std::int64_t>(client.cx) * logical.cy;
    const auto tall = static_cast<std::int64_t>(client.cy) * logical.cx;
    const LONG width = wide > tall
        ? (std::max)(1L, static_cast<LONG>(tall / logical.cy)) : client.cx;
    const LONG height = wide < tall
        ? (std::max)(1L, static_cast<LONG>(wide / logical.cx)) : client.cy;
    const LONG left = (client.cx - width) / 2;
    const LONG top = (client.cy - height) / 2;
    return {left, top, left + width, top + height};
}

struct MappedPoint {
    POINT client;
    POINT logical;
    bool inside;
};

inline MappedPoint Map_Viewport_Point(RECT viewport, SIZE logical, POINT point)
{
    const POINT client{
        std::clamp(point.x, viewport.left, viewport.right - 1),
        std::clamp(point.y, viewport.top, viewport.bottom - 1),
    };
    const auto scale = [](LONG offset, LONG display, LONG source) {
        // Integer output pixels sample the source at the center of the pixel.
        return static_cast<LONG>(((2LL * offset + 1) * source) / (2LL * display));
    };
    return {client,
        {scale(client.x - viewport.left, viewport.right - viewport.left, logical.cx),
         scale(client.y - viewport.top, viewport.bottom - viewport.top, logical.cy)},
        client.x == point.x && client.y == point.y};
}

} // namespace WindowPresentation
