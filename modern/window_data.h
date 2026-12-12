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

#if defined(_WIN64)
inline bool Adjust_Frame(HWND window, UINT dpi, RECT& bounds)
{
    return dpi && AdjustWindowRectExForDpi(&bounds, GetWindowLongW(window, GWL_STYLE),
        GetMenu(window) != nullptr, GetWindowLongW(window, GWL_EXSTYLE), dpi);
}

// WM_GETDPISCALEDSIZE includes any pending user resize. Only the non-client
// frame changes with monitor DPI. Game pixels keep their physical dimensions.
inline bool Scale_Window_Frame(HWND window, UINT dpi, SIZE& pending)
{
    RECT oldFrame{}, newFrame{};
    if (!Adjust_Frame(window, GetDpiForWindow(window), oldFrame)
        || !Adjust_Frame(window, dpi, newFrame)) return false;

    pending.cx += (newFrame.right - newFrame.left) - (oldFrame.right - oldFrame.left);
    pending.cy += (newFrame.bottom - newFrame.top) - (oldFrame.bottom - oldFrame.top);
    return true;
}
#endif

inline bool Resize_Centered(HWND window, int clientWidth, int clientHeight)
{
    RECT bounds{0, 0, clientWidth, clientHeight};
#if defined(_WIN64)
    if (!Adjust_Frame(window, GetDpiForWindow(window), bounds)) return false;
#else
    if (!AdjustWindowRectEx(&bounds, GetWindowLongW(window, GWL_STYLE),
        GetMenu(window) != nullptr, GetWindowLongW(window, GWL_EXSTYLE))) {
        return false;
    }
#endif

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
