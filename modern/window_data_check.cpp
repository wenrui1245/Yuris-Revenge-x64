// SPDX-License-Identifier: GPL-3.0-or-later
#include "window_data.h"

#include <cstdio>
#include <stdexcept>

namespace {

constexpr UINT testMessage = WM_APP + 1;
constexpr LRESULT resultFromOriginal = 41;
WNDPROC savedProc = nullptr;

void Require(bool condition, const char* text)
{
    if (!condition) throw std::runtime_error(text);
}

LRESULT CALLBACK Original_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == testMessage)
        return WindowData::Read_Pointer<int*>(window, GWLP_USERDATA) == reinterpret_cast<int*>(lparam)
            ? resultFromOriginal : -1;
    return DefWindowProc(window, message, wparam, lparam);
}

LRESULT CALLBACK Subclass_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == testMessage)
        return CallWindowProc(savedProc, window, message, wparam, lparam) + 1;
    return CallWindowProc(savedProc, window, message, wparam, lparam);
}

LRESULT CALLBACK Other_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    return CallWindowProc(Subclass_Proc, window, message, wparam, lparam);
}

class Window {
public:
    Window(DWORD style, HWND parent, HINSTANCE instance)
        : handle(CreateWindowEx(0, TEXT("YRWindowDataCheck"), nullptr, style, 0, 0, 20, 20,
                                parent, nullptr, instance, nullptr))
    {
        Require(handle != nullptr, "create the hidden test window");
    }

    ~Window() { DestroyWindow(handle); }

    HWND handle;
};

class Test_Pointer {
public:
    Test_Pointer()
    {
#ifdef _WIN64
        for (UINT_PTR high = 2; high < 8 && !address; ++high) {
            address = static_cast<int*>(VirtualAlloc(reinterpret_cast<void*>(high << 32),
                sizeof(int), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        }
#else
        address = static_cast<int*>(VirtualAlloc(nullptr, sizeof(int), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
#endif
        Require(address != nullptr, "allocate the window's user-data marker");
    }

    ~Test_Pointer() { VirtualFree(address, 0, MEM_RELEASE); }

    int* address = nullptr;
};

void Check_Windows(HINSTANCE instance)
{
    Test_Pointer marker;
    Window parent(WS_POPUP, nullptr, instance);
    Window child(WS_CHILD, parent.handle, instance);
    Window owned(WS_POPUP, parent.handle, instance);
    Require(WindowData::Read_Pointer<HWND>(child.handle, GWLP_HWNDPARENT) == parent.handle,
        "read the parent of a child window");
    Require(WindowData::Read_Pointer<HWND>(owned.handle, GWLP_HWNDPARENT) == parent.handle,
        "read the owner of a popup window");

    WindowData::Write_Pointer(child.handle, GWLP_USERDATA, marker.address);
    Require(WindowData::Read_Pointer<int*>(child.handle, GWLP_USERDATA) == marker.address,
        "round-trip all bits of a window user pointer");
    const auto value = reinterpret_cast<LPARAM>(marker.address);
    savedProc = reinterpret_cast<WNDPROC>(WindowData::Write_Pointer(child.handle, GWLP_WNDPROC, Subclass_Proc));
    Require(savedProc == Original_Proc && SendMessage(child.handle, testMessage, 0, value) == resultFromOriginal + 1,
        "forward through the saved window procedure with full user data");

    Require(WindowData::Write_Pointer(child.handle, GWLP_WNDPROC, Other_Proc)
            == reinterpret_cast<LONG_PTR>(Subclass_Proc), "install another subclass");
    Require(!WindowData::Restore_Window_Proc(child.handle, Subclass_Proc, savedProc)
            && WindowData::Read_Pointer<WNDPROC>(child.handle, GWLP_WNDPROC) == Other_Proc
            && SendMessage(child.handle, testMessage, 0, value) == resultFromOriginal + 1,
        "preserve a later subclass and its ability to forward");
    Require(WindowData::Restore_Window_Proc(child.handle, Other_Proc, Subclass_Proc)
            && WindowData::Restore_Window_Proc(child.handle, Subclass_Proc, savedProc)
            && WindowData::Restore_Window_Proc(child.handle, Subclass_Proc, savedProc)
            && SendMessage(child.handle, testMessage, 0, value) == resultFromOriginal,
        "restore the original procedure and handle repeated cleanup");
    Require(SetWindowLongPtr(child.handle, GWLP_USERDATA, 0) == value
            && !WindowData::Read_Pointer<int*>(child.handle, GWLP_USERDATA),
        "clear the stored pointer before releasing it");
}

} // namespace

int main()
{
    WNDCLASS windowClass{};
    windowClass.hInstance = GetModuleHandle(nullptr);
    windowClass.lpfnWndProc = Original_Proc;
    windowClass.lpszClassName = TEXT("YRWindowDataCheck");
    try {
        Require(RegisterClass(&windowClass) != 0, "register the hidden test window class");
        Check_Windows(windowClass.hInstance);
        Require(UnregisterClass(windowClass.lpszClassName, windowClass.hInstance) != 0,
            "destroy all test windows");
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
    std::puts("window data and subclass checks passed");
}
