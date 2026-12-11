// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>

namespace YR::Display {

HRESULT Start_Game_Display(HWND window, int width, int height);
void Stop_Game_Display() noexcept;
void Request_Game_Present() noexcept;
void Present_Game_Window(HWND window);
bool Handle_Game_Present_Timer(HWND window, WPARAM timer);
void Prepare_Game_Dialog_Window();

} // namespace YR::Display
