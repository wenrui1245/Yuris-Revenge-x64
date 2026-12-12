// SPDX-License-Identifier: GPL-3.0-or-later
#include "../window_presentation.h"

#include <cstdio>
#include <stdexcept>
#include <thread>

using WindowPresentation::Fit_Viewport;
using WindowPresentation::FrameView;
using WindowPresentation::Host;
using WindowPresentation::MappedPoint;

namespace {

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

bool Is_Rect(RECT actual, LONG left, LONG top, LONG right, LONG bottom)
{
    return actual.left == left && actual.top == top && actual.right == right && actual.bottom == bottom;
}

struct Fixture {
    Host host;
    HWND window{};
    unsigned captures{};
    unsigned presents{};
    bool frame_ready{true};
    bool presented{true};
    SIZE logical{320, 200};
    RECT viewport{};
};

bool Present(void* context, HWND window, const RECT& viewport, const FrameView& frame)
{
    auto& fixture = *static_cast<Fixture*>(context);
    Require(window == fixture.window, "present uses the attached HWND");
    Require(!GetUpdateRect(window, nullptr, FALSE), "consume WM_PAINT before Present");
    Require(frame.width == fixture.logical.cx && frame.height == fixture.logical.cy
        && frame.pitch == static_cast<size_t>(frame.width) * sizeof(*frame.pixels)
        && frame.pixels[0] == 0xf800 && frame.pixels[frame.width * frame.height - 1] == 0x07e0,
        "present receives the complete RGB565 frame");
    fixture.viewport = viewport;
    ++fixture.presents;
    SendMessageW(window, WM_PAINT, 0, 0);  // Simulate a reentrant window call during Present.
    return fixture.presented;
}

LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* fixture = reinterpret_cast<Fixture*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (fixture) {
        if (message == WM_SIZE) fixture->host.On_Size(window, wparam);
        if (message == WM_DESTROY) fixture->host.Detach(window);
        if (message == WM_PAINT && fixture->host.On_Paint(window, [&](auto& pixels) {
            ++fixture->captures;
            if (!fixture->frame_ready) return FrameView{};
            const auto size = fixture->logical;
            pixels.assign(static_cast<size_t>(size.cx) * size.cy, 0);
            pixels.front() = 0xf800;
            pixels.back() = 0x07e0;
            return FrameView{pixels.data(), size.cx, size.cy, static_cast<size_t>(size.cx) * sizeof(pixels[0])};
        })) return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

void Check_Viewport()
{
    Require(Is_Rect(Fit_Viewport({800, 480}, {320, 200}), 16, 0, 784, 480), "horizontal bars fit");
    Require(Is_Rect(Fit_Viewport({800, 640}, {320, 200}), 0, 70, 800, 570), "vertical bars fit");
    Require(Is_Rect(Fit_Viewport({801, 640}, {320, 200}), 0, 70, 801, 570), "odd remainder fit");
    Require(Is_Rect(Fit_Viewport({1, 1}, {320, 200}), 0, 0, 1, 1), "thin clients retain a pixel");
    const RECT empty = Fit_Viewport({0, 480}, {320, 200});
    Require(IsRectEmpty(&empty), "no viewport for empty client");
}

void Check_Window()
{
    constexpr wchar_t class_name[] = L"YRWindowPresentationCheck";
    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = Procedure;
    wc.lpszClassName = class_name;
    Require(RegisterClassW(&wc) != 0, "register window class");

    const auto thread = GetCurrentThreadId();
    const auto original_desktop = GetThreadDesktop(thread);
    const auto desktop = CreateDesktopW(L"YRWindowPresentationCheck", nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    Require(desktop != nullptr && SetThreadDesktop(desktop), "create and attach a private desktop");

    Fixture fixture;
    fixture.window = CreateWindowExW(0, class_name, L"", WS_POPUP | WS_VISIBLE, 0, 0, 800, 480,
        nullptr, nullptr, instance, &fixture);
    const auto window = fixture.window;
    Require(window != nullptr, "create hidden window");
    SendMessageW(window, WM_PAINT, 0, 0);
    Require(fixture.captures == 0, "unattached window does not capture");

    bool cross_thread_attached = true;
    std::thread wrong_thread([&] { cross_thread_attached = fixture.host.Attach(window, {320, 200}, Present, &fixture); });
    wrong_thread.join();
    Require(!cross_thread_attached, "only the window owner can attach");
    Require(fixture.host.Attach(window, {320, 200}, Present, &fixture), "attach window");
    Require(GetUpdateRect(window, nullptr, FALSE), "attach schedules a paint");
    Require(!fixture.host.Attach(window, {320, 200}, Present, &fixture), "avoid duplicate attachment");
    SendMessageW(window, WM_PAINT, 0, 0);
    Require(fixture.captures == 1 && fixture.presents == 1, "present once through reentrant paint");
    Require(!GetUpdateRect(window, nullptr, FALSE), "painting does not requeue itself");
    Require(Is_Rect(fixture.viewport, 16, 0, 784, 480), "present uses a fitted viewport");

    MappedPoint mapped{};
    Require(fixture.host.Map_Client_Point(window, {-10, 500}, mapped) && !mapped.inside
        && mapped.client.x == 16 && mapped.client.y == 479 && mapped.logical.x == 0 && mapped.logical.y == 199,
        "letterbox and captured mouse clamp to the last logical pixel");
    POINT screen{783, 479};
    Require(ClientToScreen(window, &screen) && fixture.host.Map_Screen_Point(window, screen)
        && screen.x == 319 && screen.y == 199, "screen polling reaches the last logical pixel");

    POINT hover{783, 479};
    Require(ClientToScreen(window, &hover) && fixture.host.Map_Hover_Point(window, hover)
        && hover.x == 319 && hover.y == 199, "tooltips share the scaled mouse coordinates");
    POINT border{15, 100};
    Require(ClientToScreen(window, &border) && !fixture.host.Map_Hover_Point(window, border),
        "black bars do not trigger tooltips");
    SendMessageW(window, WM_SIZE, SIZE_MINIMIZED, 0);
    Require(!GetUpdateRect(window, nullptr, FALSE), "minimizing does not schedule a redraw");
    Require(SetWindowPos(window, nullptr, 0, 0, 640, 480, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE),
        "resize hidden window");
    SendMessageW(window, WM_SIZE, SIZE_RESTORED, MAKELPARAM(640, 480));
    Require(GetUpdateRect(window, nullptr, FALSE), "restoring schedules a redraw");
    SendMessageW(window, WM_PAINT, 0, 0);
    Require(fixture.presents == 2 && Is_Rect(fixture.viewport, 0, 40, 640, 440), "present uses resized viewport");

    fixture.frame_ready = false;
    InvalidateRect(window, nullptr, FALSE);
    SendMessageW(window, WM_PAINT, 0, 0);
    Require(fixture.presents == 2 && !GetUpdateRect(window, nullptr, FALSE), "missing source paints once without Present");
    fixture.frame_ready = true;

    fixture.logical = {640, 480};
    fixture.presented = false;
    SendMessageW(window, WM_PAINT, 0, 0);
    Require(fixture.host.Map_Client_Point(window, {639, 439}, mapped) && mapped.logical.x == 319,
        "a failed Present preserves input coordinates of the previous frame");
    fixture.presented = true;
    SendMessageW(window, WM_PAINT, 0, 0);
    Require(fixture.host.Map_Client_Point(window, {639, 479}, mapped) && mapped.logical.x == 639 && mapped.logical.y == 479,
        "the next frame updates the logical dimensions");

    SendMessageW(window, WM_CLOSE, 0, 0);
    Require(!IsWindow(window) && !fixture.host.Is_Attached(window), "normal close destroys the window and detaches");
    Require(SetThreadDesktop(original_desktop) && CloseDesktop(desktop), "close private desktop");
}

} // namespace

int main()
{
    static_assert(sizeof(void*) == 8);
    try {
        Check_Viewport();
        Check_Window();
        std::puts("Window presentation, viewport mapping, redraw and detachment passed.");
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "%s\n", failure.what());
        return 1;
    }
}
