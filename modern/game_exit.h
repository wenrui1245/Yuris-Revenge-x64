// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>

namespace GameExit {

using GameEntry = int (*)(int, char**);
using ExceptionReporter = void (*)(EXCEPTION_POINTERS*);

int Run(GameEntry entry, int argc, char** argv, ExceptionReporter report);
[[noreturn]] void Abort(EXCEPTION_POINTERS* exception, ExceptionReporter report);
[[noreturn]] void Terminate(UINT code);
bool Handle_Close_Request(HWND window, HWND mainWindow, UINT message, WPARAM command,
                          int readyToQuit, HWND (*activeMenu)());
bool Close_Window(HWND window, int& readyToQuit);

} // namespace GameExit
