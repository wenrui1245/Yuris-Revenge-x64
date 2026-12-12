// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "window_viewport.h"
#include "../window_data.h"

namespace WindowPresentation {

// Only the front end switches back to a native-size client. Match dialogs
// share the current DX11 viewport and leave the user's window untouched.
inline void Prepare_Dialog_Client(HWND window, SIZE logical, bool in_match)
{
    if (in_match || !window || logical.cx <= 0 || logical.cy <= 0 || IsIconic(window)) return;
    RECT client{};
    if (GetClientRect(window, &client) && (client.right != logical.cx || client.bottom != logical.cy)) {
        WindowData::Resize_Centered(window, logical.cx, logical.cy);
    }
}

// Owner-drawn child windows keep their logical layout. Win32 initially picks
// an HWND in physical pixels, which can even be the game window itself.
// Return false to consume a click outside the displayed modal UI.
inline bool Route_Dialog_Mouse(HWND window, HWND dialog, SIZE logical, MSG& msg)
{
    if (msg.message < WM_MOUSEMOVE || msg.message > WM_MBUTTONDBLCLK
        || !dialog || !IsChild(window, dialog)
        || (msg.hwnd != window && !IsChild(window, msg.hwnd))) return true;

    RECT client{};
    if (!GetClientRect(window, &client)
        || (client.right == logical.cx && client.bottom == logical.cy)) return true;
    const RECT viewport = Fit_Viewport({client.right, client.bottom}, logical);
    if (IsRectEmpty(&viewport)) return true;

    const POINTS local = MAKEPOINTS(msg.lParam);
    POINT point{local.x, local.y};
    MapWindowPoints(msg.hwnd, window, &point, 1);
    const auto mapped = Map_Viewport_Point(viewport, logical, point);

    HWND target = GetCapture();
    if (target) {
        if (target != dialog && !IsChild(dialog, target)) return true;
    } else {
        if (!mapped.inside) return false;
        point = mapped.logical;
        MapWindowPoints(window, dialog, &point, 1);
        target = ChildWindowFromPointEx(dialog, point, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT);
        if (!target) return false;
    }

    // Captured buttons must see an outside release, not a clamped edge click.
    point = mapped.logical;
    MapWindowPoints(window, target, &point, 1);
    msg.hwnd = target;
    msg.lParam = mapped.inside ? MAKELPARAM(point.x, point.y) : MAKELPARAM(-1, -1);
    return true;
}

} // namespace WindowPresentation
