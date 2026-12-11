// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>

namespace WindowData {

template<class Pointer>
Pointer Read_Pointer(HWND window, int index)
{
    return reinterpret_cast<Pointer>(GetWindowLongPtr(window, index));
}

template<class Pointer>
LONG_PTR Write_Pointer(HWND window, int index, Pointer pointer)
{
    return SetWindowLongPtr(window, index, reinterpret_cast<LONG_PTR>(pointer));
}

inline bool Restore_Window_Proc(HWND window, WNDPROC replacement, WNDPROC original)
{
    const auto current = Read_Pointer<WNDPROC>(window, GWLP_WNDPROC);
    if (current == original) return true;
    return current == replacement && Write_Pointer(window, GWLP_WNDPROC, original) != 0;
}

inline bool Resize_Centered(HWND window, int clientWidth, int clientHeight)
{
    RECT bounds{0, 0, clientWidth, clientHeight};
    if (!AdjustWindowRectEx(&bounds, GetWindowLongW(window, GWL_STYLE),
        GetMenu(window) != nullptr, GetWindowLongW(window, GWL_EXSTYLE))) {
        return false;
    }

    const LONG width = bounds.right - bounds.left;
    const LONG height = bounds.bottom - bounds.top;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    const HMONITOR display = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    const UINT flags = SWP_NOACTIVATE | SWP_NOZORDER;
    if (!GetMonitorInfoW(display, &monitor)) {
        return SetWindowPos(window, nullptr, 0, 0, width, height, flags | SWP_NOMOVE) != 0;
    }

    const RECT &work = monitor.rcWork;
    const LONG spareWidth = work.right - work.left - width;
    const LONG spareHeight = work.bottom - work.top - height;
    // Keep the title bar within the work area even if the window exceeds it.
    const LONG x = work.left + (spareWidth > 0 ? spareWidth / 2 : 0);
    const LONG y = work.top + (spareHeight > 0 ? spareHeight / 2 : 0);
    return SetWindowPos(window, nullptr, x, y, width, height, flags) != 0;
}

inline bool Update_Activation(HWND window, HWND mainWindow, WPARAM activation, int readyToQuit, bool& focused)
{
    const bool active = activation != 0;
    if (!mainWindow || window != mainWindow || readyToQuit || focused == active) return false;
    focused = active;
    return true;
}

} // namespace WindowData
