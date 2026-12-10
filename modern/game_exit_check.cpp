// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_exit.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

constexpr DWORD gameFault = 0xE1230042;
bool reporterFaults = false;
int exitState = 0;
int destroyCalls = 0;

void Emit(const char* message)
{
    DWORD written = 0;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), message,
        static_cast<DWORD>(std::strlen(message)), &written, nullptr);
}

void Report(EXCEPTION_POINTERS* exception)
{
    Emit(exception && exception->ExceptionRecord->ExceptionCode == gameFault ? "reported\n" : "wrong fault\n");
    if (reporterFaults) RaiseException(gameFault + 1, 0, 0, nullptr);
}

int Faulting_Game(int, char**)
{
    __try {
        RaiseException(gameFault, 0, 0, nullptr);
    } __finally {
        Emit("unwound\n");
    }
    return EXIT_FAILURE;
}

int Return_Status(int status, char**)
{
    return status;
}

bool Check_Disabled_Filter()
{
    __try {
        GameExit::Run(Faulting_Game, 0, nullptr, nullptr);
    } __except (GetExceptionCode() == gameFault ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return true;
    }
    return false;
}

LONG WINAPI Worker_Exception(EXCEPTION_POINTERS* exception)
{
    GameExit::Abort(exception, Report);
}

DWORD WINAPI Run_Worker(void*)
{
    return Faulting_Game(0, nullptr);
}

int Run_Fault_Child(const char* mode)
{
    std::atexit([] { Emit("normal cleanup\n"); });
    reporterFaults = std::strcmp(mode, "reporter-fault") == 0;
    if (std::strcmp(mode, "worker-fault") == 0) {
        SetUnhandledExceptionFilter(Worker_Exception);
        const auto worker = CreateThread(nullptr, 0, Run_Worker, nullptr, 0, nullptr);
        if (!worker) return 2;
        WaitForSingleObject(worker, INFINITE);
        CloseHandle(worker);
    } else {
        GameExit::Run(Faulting_Game, 0, nullptr, Report);
    }
    Emit("returned from fault\n");
    return 3;
}

bool Check_Fault_Child(const wchar_t* mode)
{
    wchar_t executable[MAX_PATH] = {};
    const auto length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
    if (!length || length >= MAX_PATH) return false;
    std::wstring command = L"\"" + std::wstring(executable) + L"\" " + mode;

    SECURITY_ATTRIBUTES attributes{sizeof(attributes), nullptr, TRUE};
    HANDLE reader = nullptr, writer = nullptr;
    if (!CreatePipe(&reader, &writer, &attributes, 0)) return false;
    const auto input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        &attributes, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = input;
    startup.hStdOutput = writer;
    startup.hStdError = writer;
    PROCESS_INFORMATION child{};
    const bool launched = input != INVALID_HANDLE_VALUE
        && SetHandleInformation(reader, HANDLE_FLAG_INHERIT, 0)
        && CreateProcessW(executable, command.data(), nullptr, nullptr, TRUE,
            CREATE_NO_WINDOW, nullptr, nullptr, &startup, &child);
    if (input != INVALID_HANDLE_VALUE) CloseHandle(input);
    CloseHandle(writer);
    if (!launched) {
        CloseHandle(reader);
        return false;
    }
    CloseHandle(child.hThread);

    DWORD exitCode = 0;
    const bool finished = WaitForSingleObject(child.hProcess, 5000) == WAIT_OBJECT_0;
    if (!finished) TerminateProcess(child.hProcess, 4);
    const bool codeMatches = finished && GetExitCodeProcess(child.hProcess, &exitCode) && exitCode == gameFault;
    CloseHandle(child.hProcess);

    char output[128] = {};
    DWORD count = 0;
    if (finished) ReadFile(reader, output, sizeof(output) - 1, &count, nullptr);
    CloseHandle(reader);
    if (!codeMatches || std::strcmp(output, "reported\n") != 0) {
        std::fprintf(stderr, "Fault child failed with exit code %08lX and output %s\n", exitCode, output);
        return false;
    }
    return true;
}

LRESULT CALLBACK Exit_Window_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_DESTROY && exitState == 1) ++destroyCalls;
    return DefWindowProcW(window, message, wparam, lparam);
}

bool Check_Window_Close()
{
    const auto instance = GetModuleHandleW(nullptr);
    const wchar_t* name = L"YRGameExitCheck";
    WNDCLASSW windowClass{};
    windowClass.hInstance = instance;
    windowClass.lpfnWndProc = Exit_Window_Proc;
    windowClass.lpszClassName = name;
    if (!RegisterClassW(&windowClass)) return false;
    const auto window = CreateWindowExW(0, name, L"", 0, 0, 0, 0, 0, HWND_MESSAGE,
        nullptr, instance, nullptr);
    const bool closed = window && GameExit::Close_Window(window, exitState)
        && exitState == 2 && destroyCalls == 1 && !IsWindow(window);
    const bool missing = GameExit::Close_Window(nullptr, exitState) && exitState == 2 && destroyCalls == 1;
    const bool unregistered = UnregisterClassW(name, instance) != FALSE;
    return closed && missing && unregistered;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc == 2) return Run_Fault_Child(argv[1]);

    if (GameExit::Run(Return_Status, EXIT_SUCCESS, nullptr, Report) != EXIT_SUCCESS
        || GameExit::Run(Return_Status, EXIT_FAILURE, nullptr, Report) != EXIT_FAILURE
        || !Check_Disabled_Filter() || !Check_Window_Close()) {
        std::fputs("Controlled return or window shutdown failed validation.\n", stderr);
        return 1;
    }
    if (!Check_Fault_Child(L"game-fault") || !Check_Fault_Child(L"reporter-fault")
        || !Check_Fault_Child(L"worker-fault")) return 1;

    std::puts("Game exit checks passed.");
    return 0;
}
