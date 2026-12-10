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

inline bool Update_Activation(HWND window, HWND mainWindow, WPARAM activation, int readyToQuit, bool& focused)
{
    const bool active = activation != 0;
    if (!mainWindow || window != mainWindow || readyToQuit || focused == active) return false;
    focused = active;
    return true;
}

} // namespace WindowData
