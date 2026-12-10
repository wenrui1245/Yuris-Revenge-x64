// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_exit.h"
#include "mouse_worker.h"
#include "window_data.h"

#include <atomic>
#include <cstdio>
#include <stdexcept>

namespace {

constexpr wchar_t className[] = L"YRWindowLifecycleCheck";
constexpr WPARAM pointerMessageMarker = 0x100000000ull;

void Require(bool success, const char* message)
{
    if (!success) throw std::runtime_error(message);
}

struct Event {
    HANDLE handle = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ~Event() { if (handle) CloseHandle(handle); }
};

struct State {
    HWND main = nullptr;
    HWND child = nullptr;
    int readyToQuit = 0;
    bool focused = false;
    unsigned lost = 0;
    unsigned restored = 0;
    unsigned ticks = 0;
    unsigned destroyed = 0;
    std::atomic<unsigned> polls = 0;
    std::atomic<unsigned> invalidPolls = 0;
    Event polled;

    ~State() { if (main) GameExit::Close_Window(main, readyToQuit); }
};

LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        WindowData::Write_Pointer(window, GWLP_USERDATA, create->lpCreateParams);
        return TRUE;
    }

    auto* state = WindowData::Read_Pointer<State*>(window, GWLP_USERDATA);
    if (!state) return DefWindowProcW(window, message, wparam, lparam);

    switch (message) {
    case WM_ACTIVATEAPP:
        if (WindowData::Update_Activation(window, state->main, wparam, state->readyToQuit, state->focused)) {
            if (state->focused) ++state->restored;
            else ++state->lost;
        }
        return 0;
    case WM_MOVING:
        if (wparam != pointerMessageMarker || static_cast<UINT_PTR>(lparam) <= 0xFFFFFFFFull) return FALSE;
        reinterpret_cast<RECT*>(lparam)->right = 77;
        return TRUE;
    case WM_TIMER:
        ++state->ticks;
        return 0;
    case WM_DESTROY:
        if (window == state->main) {
            SendMessageW(window, WM_ACTIVATEAPP, !state->focused, 0);
            state->focused = false;
            state->main = nullptr;
        }
        return 0;
    case WM_NCDESTROY:
        ++state->destroyed;
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

void Pump_For(DWORD milliseconds)
{
    const auto end = GetTickCount64() + milliseconds;
    for (auto now = GetTickCount64(); now < end; now = GetTickCount64()) {
        MsgWaitForMultipleObjectsEx(0, nullptr, static_cast<DWORD>(end - now), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
    }
}

void Poll(void* context)
{
    auto& state = *static_cast<State*>(context);
    if (!IsWindow(state.main)) ++state.invalidPolls;
    ++state.polls;
    SetEvent(state.polled.handle);
}

void Check_Lifecycle(HINSTANCE instance)
{
    State state;
    const auto main = CreateWindowExW(0, className, L"", WS_OVERLAPPED, 0, 0, 160, 100, nullptr,
        nullptr, instance, &state);
    Require(main != nullptr, "create the hidden main window");
    state.main = main;
    state.child = CreateWindowExW(0, className, L"", WS_CHILD, 0, 0, 40, 20, main, nullptr, instance, &state);
    Require(state.child != nullptr, "create a child window");

    SendMessageW(main, WM_ACTIVATEAPP, TRUE, 0);
    SendMessageW(main, WM_ACTIVATEAPP, TRUE, 0);
    SendMessageW(state.child, WM_ACTIVATEAPP, FALSE, 0);
    Require(state.focused && state.restored == 1 && state.lost == 0, "deduplicate activation and ignore other windows");
    SendMessageW(main, WM_ACTIVATEAPP, FALSE, 0);
    SendMessageW(main, WM_ACTIVATEAPP, FALSE, 0);
    Require(!state.focused && state.lost == 1, "dispatch focus loss once");
    SendMessageW(main, WM_ACTIVATEAPP, TRUE, 0);
    Require(state.focused && state.restored == 2, "restore focus");

    auto* bounds = static_cast<RECT*>(VirtualAlloc(nullptr, sizeof(RECT),
        MEM_RESERVE | MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE));
    Require(bounds && reinterpret_cast<UINT_PTR>(bounds) > 0xFFFFFFFFull, "allocate a moving rectangle above 4 GiB");
    const bool moved = SendMessageW(main, WM_MOVING, pointerMessageMarker, reinterpret_cast<LPARAM>(bounds))
        && bounds->right == 77;
    VirtualFree(bounds, 0, MEM_RELEASE);
    Require(moved, "dispatch full-width window message parameters");

    Require(SetTimer(state.child, 1, USER_TIMER_MINIMUM, nullptr) != 0, "start a child-window timer");
    MouseWorker worker;
    Require(state.polled.handle && worker.Start(Poll, &state), "start a mouse polling worker");
    Require(WaitForSingleObject(state.polled.handle, 2000) == WAIT_OBJECT_0, "poll a live window");
    for (int attempt = 0; attempt < 10 && state.ticks == 0; ++attempt) Pump_For(25);
    Require(state.ticks > 0, "dispatch the child-window timer");

    Require(worker.Stop(2000) && worker.Stop(0), "join the worker before closing the window");
    const auto polls = state.polls.load();
    const auto ticks = state.ticks;
    const auto child = state.child;
    Require(GameExit::Close_Window(main, state.readyToQuit), "destroy the main window synchronously");
    Require(!IsWindow(main) && !IsWindow(child) && state.destroyed == 2 && !state.main
        && state.readyToQuit == 2, "destroy parent and child windows exactly once");
    Require(!state.focused && state.lost == 1 && state.restored == 2, "ignore activation during destruction");
    Pump_For(40);
    Require(state.polls.load() == polls && state.invalidPolls.load() == 0 && state.ticks == ticks,
        "receive no polling or timer callbacks after close");
}

struct BlockingPoll {
    Event entered;
    Event release;
};

void Blocked_Poll(void* context)
{
    auto& block = *static_cast<BlockingPoll*>(context);
    SetEvent(block.entered.handle);
    WaitForSingleObject(block.release.handle, 2500);
}

void Check_Stop_Timeout()
{
    BlockingPoll block;
    MouseWorker worker;
    Require(block.entered.handle && block.release.handle && worker.Start(Blocked_Poll, &block),
        "start a worker with a pending callback");
    const bool entered = WaitForSingleObject(block.entered.handle, 2000) == WAIT_OBJECT_0;
    const bool joinedWhileBusy = worker.Stop(0);
    SetEvent(block.release.handle);
    Require(entered && !joinedWhileBusy && worker.Stop(2000), "retain worker handles until its pending callback returns");
    ResetEvent(block.entered.handle);
    Require(worker.Start(Blocked_Poll, &block) && WaitForSingleObject(block.entered.handle, 2000) == WAIT_OBJECT_0
        && worker.Stop(2000), "restart polling after joining the previous thread");
}

} // namespace

int main()
{
    try {
        WNDCLASSW windowClass{};
        windowClass.hInstance = GetModuleHandleW(nullptr);
        windowClass.lpfnWndProc = Procedure;
        windowClass.lpszClassName = className;
        Require(RegisterClassW(&windowClass) != 0, "register the lifecycle test class");
        for (int i = 0; i < 5; ++i) Check_Lifecycle(windowClass.hInstance);
        Check_Stop_Timeout();
        Require(UnregisterClassW(className, windowClass.hInstance) != FALSE, "release the lifecycle test class");
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "Window lifecycle failed: %s\n", failure.what());
        return 1;
    }

    std::puts("Window lifecycle checks passed.");
    return 0;
}
