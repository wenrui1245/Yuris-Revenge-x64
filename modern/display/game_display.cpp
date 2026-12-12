// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_display.h"

#include "dx11_presenter.h"
#include "dx11_menu_layer.h"
#include "dx11_movie_layer.h"
#include "game_movie.h"
#include "window_presentation.h"
#include "game/gpu_sprite_batch.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <d3d11.h>
#include <wrl/client.h>

void Trace_Startup(const char* stage, HRESULT result);

namespace YR::Display {
namespace {

struct MenuMovie {
    BinkInfo* owner = nullptr;
    HWND dialog = nullptr;
    HWND control = nullptr;
    Dx11MovieLayer layer;
    bool traced = false;
};

struct GameDisplay {
    Dx11Presenter presenter;
    Dx11MenuLayer menu;
    MenuMovie movie;
    HWND window = nullptr;
    HRESULT lastFailure = S_OK;
    HRESULT lastCursorFailure = S_OK;
    unsigned tracedMenuItems = 0;
    bool presented = false;
    bool gpuMenu = false;
};

constexpr UINT_PTR presentTimer = 0xD311;
GameDisplay display;
std::atomic<bool> framePending = false;
// A paint request can be consumed before a frame can be borrowed (e.g.
// while minimized). Retain invalidation until the source is actually read.
std::atomic<bool> baseDirty = true;

HRESULT Initialize_Presenter(Dx11Presenter& presenter, HWND window)
{
    char preference[32]{};
    const DWORD length = GetEnvironmentVariableA("YR_X64_GPU_PREFERENCE", preference, sizeof preference);
    const bool lowPower = length && length < sizeof preference && std::strcmp(preference, "power-saving") == 0;
    const HRESULT result = presenter.Initialize(window, Dx11Driver::HardwareThenWarp,
        lowPower ? GpuPreference::MinimumPower : GpuPreference::HighPerformance);
    if (FAILED(result) || !GetEnvironmentVariableW(L"YR_X64_STARTUP_TRACE", nullptr, 0)) return result;

    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgi;
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC desc{};
    if (presenter.Get_Device(device, context) && SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&dxgi)))
        && SUCCEEDED(dxgi->GetAdapter(&adapter)) && SUCCEEDED(adapter->GetDesc(&desc))) {
        char name[512]{}, line[640]{};
        WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name, sizeof name, nullptr, nullptr);
        std::snprintf(line, sizeof line, "DX11 adapter %s [%04X:%04X] feature level 0x%04X", name,
            desc.VendorId, desc.DeviceId, static_cast<unsigned>(device->GetFeatureLevel()));
        Trace_Startup(line, S_OK);
    }
    return result;
}

SIZE Present_Game_Frame(void* context, HWND window, SIZE client, const WindowPresentation::FrameSource& source)
{
    auto& game = *static_cast<GameDisplay*>(context);
    SIZE logical{};
    unsigned menuDrawn = 0;
    const auto draw = [&]() -> HRESULT {
        logical = {};
        menuDrawn = 0;
        HRESULT result = S_FALSE;
        const bool read = source([&](const WindowPresentation::FrameView& frame) {
            Rgb565FrameView rgb565{frame.pixels, static_cast<std::uint32_t>(frame.width),
                static_cast<std::uint32_t>(frame.height), frame.pitch};
            logical = {frame.width, frame.height};
            const bool changed = baseDirty.exchange(false, std::memory_order_relaxed);
            if (!Try_Present_Sprites(game.presenter, rgb565, changed, result)) {
                result = game.presenter.Submit(rgb565);
            }
            if (result == S_OK) {
                if (game.movie.dialog || game.menu.Has_Items()) {
                    RECT occlusion[2]{};
                    ID3D11Device* device;
                    ID3D11DeviceContext* renderContext;
                    const HWND menu = Active_Game_Menu(occlusion);
                    if (menu && game.presenter.Get_Device(device, renderContext)) {
                        auto& movie = game.movie;
                        if (menu == movie.dialog && IsWindowVisible(movie.control)
                            && movie.layer.Draw(*renderContext, client, logical, occlusion) && !movie.traced) {
                            Trace_Startup("DX11 menu movie", S_OK);
                            movie.traced = true;
                        }
                        if (menu == game.menu.Owner()) {
                            menuDrawn = game.menu.Draw(*renderContext, menu, client, logical, occlusion);
                        }
                    }
                }
                const HRESULT overlay = game.presenter.Draw_Cursor(Get_Game_Cursor(), logical);
                if (overlay == DXGI_ERROR_DEVICE_REMOVED || overlay == DXGI_ERROR_DEVICE_RESET) result = overlay;
                else if (FAILED(overlay) && overlay != game.lastCursorFailure) Trace_Startup("DX11 cursor failed", overlay);
                game.lastCursorFailure = overlay;
            }
        });
        return read ? result : S_FALSE;
    };

    // Resizing, swap-chain Present and device recovery run without either
    // source lock. Recovery takes a fresh view for its second upload.
    HRESULT result = game.presenter.Resize(client.cx, client.cy);
    if (result == S_OK) result = game.presenter.Draw_Then_Present(draw);
    if (game.window != window) return {};
    if (result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET) {
        Trace_Startup("DX11 device reset requested", result);
        const HWND menu = game.movie.dialog ? game.movie.dialog : game.menu.Owner();
        game.movie.layer = {};
        game.movie.dialog = nullptr;
        game.menu = {};
        result = Initialize_Presenter(game.presenter, window);
        if (result == S_OK && menu && IsWindowVisible(menu)) {
            // Repaint the controls against the new device before presenting the
            // menu again. This runs after the previous frame released its locks.
            RedrawWindow(menu, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
            Request_Game_Present();
            return {};
        }
        if (result == S_OK) result = game.presenter.Draw_Then_Present(draw);
        if (game.window != window) return {};
    }
    if (FAILED(result)) {
        if (result != game.lastFailure) Trace_Startup("DX11 present failed", result);
        game.lastFailure = result;
        return {};
    }
    if (result == S_FALSE) return {};
    game.lastFailure = S_OK;
    constexpr unsigned decoration = 1u << static_cast<unsigned>(MenuItem::Decoration);
    if ((menuDrawn & decoration) && !(game.tracedMenuItems & decoration)) {
        Trace_Startup("DX11 menu decoration", result);
    }
    constexpr unsigned grips = (MenuTrackDrawn - 1u) & ~decoration;
    if ((menuDrawn & grips) && !(game.tracedMenuItems & grips)) {
        Trace_Startup("DX11 menu grip", result);
    }
    if ((menuDrawn & MenuTrackDrawn) && !(game.tracedMenuItems & MenuTrackDrawn)) {
        Trace_Startup("DX11 menu track", result);
    }
    game.tracedMenuItems |= menuDrawn;
    if (!game.presented && result == S_OK) {
        Trace_Startup("DX11 first present", result);
        game.presented = true;
    }
    return logical;
}

} // namespace

HRESULT Start_Game_Display(HWND window, int width, int height)
{
    if (display.window || width <= 0 || height <= 0) return E_INVALIDARG;
    const HRESULT result = Initialize_Presenter(display.presenter, window);
    if (FAILED(result)) return result;
    if (!WindowPresentation::GameWindow.Attach(window, {width, height}, Present_Game_Frame, &display)) {
        display.presenter.Reset();
        return E_FAIL;
    }
    if (!SetTimer(window, presentTimer, USER_TIMER_MINIMUM, nullptr)) {
        WindowPresentation::GameWindow.Detach(window);
        display.presenter.Reset();
        return E_FAIL;
    }
    display.window = window;
    wchar_t menu[2]{};
    const DWORD configured = GetEnvironmentVariableW(L"YR_X64_GPU_MENU", menu, 2);
    display.gpuMenu = configured == 0 || (configured == 1 && menu[0] == L'1');
    return S_OK;
}

void Register_Menu_Movie(BinkInfo* movie) noexcept
{
    wchar_t enabled[2]{};
    if (!display.gpuMenu || (GetEnvironmentVariableW(L"YR_X64_GPU_MOVIE", enabled, 2) == 1
        && enabled[0] == L'0')) return;
    display.movie = {};
    display.movie.owner = movie;
}

void Unregister_Menu_Movie(BinkInfo* movie) noexcept
{
    if (display.movie.owner != movie) return;
    const bool redraw = display.movie.dialog != nullptr;
    display.movie = {};
    if (redraw) Request_Cursor_Present();
}

bool Try_Upload_Menu_Movie(BinkInfo* movie, int x, int y)
{
    auto& layer = display.movie;
    if (movie != layer.owner) return false;
    RECT cover[2]{};
    HWND dialog = Active_Game_Menu(cover);
    HWND control = dialog ? GetDlgItem(dialog, 0x71A) : nullptr;
    LegacyBink::VideoPlanes frame{};
    ID3D11Device* device;
    ID3D11DeviceContext* context;
    if (control && IsWindowVisible(control) && LegacyBink::Frame_Planes(movie, frame)
        && display.presenter.Get_Device(device, context)
        && layer.layer.Upload(*device, *context, frame, {x, y})) {
        layer.dialog = dialog;
        layer.control = control;
        Request_Cursor_Present();
        return true;
    }
    layer.dialog = nullptr;
    return false;
}

bool Game_Menu_Enabled() noexcept
{
    return display.gpuMenu;
}

bool Menu_Grip_Ready(HWND dialog) noexcept
{
    return display.menu.Has_Grip(dialog);
}

bool Upload_Menu_Grip(HWND dialog, SIZE size, const void* pixels, unsigned pitch)
{
    ID3D11Device* device;
    ID3D11DeviceContext* context;
    return display.gpuMenu && display.presenter.Get_Device(device, context)
        && display.menu.Upload_Grip(*context, dialog, size, pixels, pitch);
}

bool Set_Menu_Grip(HWND dialog, HWND control, MenuItem item, RECT area, int disabledAlpha)
{
    return display.menu.Set_Grip(dialog, control, item, area, disabledAlpha);
}

bool Menu_Number_Art_Ready(HWND dialog, const void* bitmaps) noexcept
{
    return display.menu.Has_Number_Art(dialog, bitmaps);
}

bool Upload_Menu_Number_Art(HWND dialog, const MenuNumberArt& art)
{
    ID3D11Device* device;
    ID3D11DeviceContext* context;
    return display.gpuMenu && display.presenter.Get_Device(device, context)
        && display.menu.Upload_Number_Art(*context, dialog, art);
}

bool Set_Menu_Track(HWND dialog, HWND control, MenuItem item, POINT position,
    const MenuTrack& track, int disabledAlpha, const void* pixels, unsigned pitch)
{
    ID3D11Device* device;
    ID3D11DeviceContext* context;
    return display.gpuMenu && display.presenter.Get_Device(device, context)
        && display.menu.Set_Track(*context, dialog, control, item, position, track, disabledAlpha, pixels, pitch);
}

bool Set_Menu_Decoration(HWND dialog, HWND control, RECT area, const std::uint8_t* indices,
    const std::uint16_t* palette)
{
    ID3D11Device* device;
    ID3D11DeviceContext* context;
    return display.gpuMenu && display.presenter.Get_Device(device, context)
        && display.menu.Set_Decoration(*context, dialog, control, area, indices, palette);
}

void Remove_Game_Menu_Item(HWND window) noexcept
{
    if (display.gpuMenu && display.menu.Remove(window)) Request_Cursor_Present();
}

bool Get_Game_D3D11_Device(ID3D11Device*& device, ID3D11DeviceContext*& context) noexcept
{
    return display.presenter.Get_Device(device, context);
}

void Stop_Game_Display() noexcept
{
    if (display.window) {
        KillTimer(display.window, presentTimer);
        WindowPresentation::GameWindow.Detach(display.window);
    }
    display.menu = {};
    display.movie = {};
    display.presenter.Reset();
    display.window = nullptr;
    display.lastFailure = S_OK;
    display.lastCursorFailure = S_OK;
    display.tracedMenuItems = 0;
    display.presented = false;
    display.gpuMenu = false;
    framePending.store(false, std::memory_order_relaxed);
    baseDirty.store(true, std::memory_order_relaxed);
}

void Request_Game_Present() noexcept
{
    baseDirty.store(true, std::memory_order_relaxed);
    Request_Cursor_Present();
}

void Request_Cursor_Present() noexcept
{
    // A cursor-only update leaves the retained scene intact. Coalesce moves
    // until the next paint rather than competing with child control paints.
    framePending.store(true, std::memory_order_relaxed);
}

void Present_Game_Window(HWND window)
{
    if (framePending.exchange(false, std::memory_order_relaxed) && !IsIconic(window)) {
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOCHILDREN);
    }
}

bool Handle_Game_Present_Timer(HWND window, WPARAM timer)
{
    if (window != display.window || timer != presentTimer) return false;
    Present_Game_Window(window);
    return true;
}

} // namespace YR::Display
