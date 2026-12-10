// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_exit.h"

#include <intrin.h>

int GameExit::Run(GameEntry entry, int argc, char** argv, ExceptionReporter report)
{
    if (!report) return entry(argc, argv);

    __try {
        return entry(argc, argv);
    } __except ((Abort(GetExceptionInformation(), report), EXCEPTION_EXECUTE_HANDLER)) {
        __assume(0);
    }
}

[[noreturn]] void GameExit::Abort(EXCEPTION_POINTERS* exception, ExceptionReporter report)
{
    const auto code = exception && exception->ExceptionRecord
        ? exception->ExceptionRecord->ExceptionCode : ERROR_UNHANDLED_EXCEPTION;

    __try {
        report(exception);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // The original exception code remains available if report generation faults.
    }
    // Terminate from the filter before unwinding through the faulted game state.
    Terminate(code);
}

[[noreturn]] void GameExit::Terminate(UINT code)
{
    TerminateProcess(GetCurrentProcess(), code);
    __fastfail(FAST_FAIL_FATAL_APP_EXIT);
}

bool GameExit::Close_Window(HWND window, int& readyToQuit)
{
    readyToQuit = 1;
    const bool closed = !window || DestroyWindow(window);
    readyToQuit = 2;
    return closed;
}
