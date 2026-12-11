// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_display.h"

#include "dx11_presenter.h"
#include "window_presentation.h"
#include "game/gpu_sprite_batch.h"

#include <atomic>
#include <dxgi.h>

void Trace_Startup(const char* stage, HRESULT result);

namespace YR::Display {
namespace {

struct GameDisplay {
    Dx11Presenter presenter;
    HWND window = nullptr;
    HRESULT lastFailure = S_OK;
    bool presented = false;
};

constexpr UINT_PTR presentTimer = 0xD311;
GameDisplay display;
std::atomic<bool> framePending = false;

bool Present_Game_Frame(void* context, HWND window, const RECT&, const WindowPresentation::FrameView& frame)
{
    auto& game = *static_cast<GameDisplay*>(context);
    RECT client{};
    if (!GetClientRect(window, &client) || IsRectEmpty(&client)) return false;

    Rgb565FrameView source{frame.pixels, static_cast<std::uint32_t>(frame.width),
        static_cast<std::uint32_t>(frame.height), frame.pitch};
    HRESULT result = game.presenter.Resize(client.right, client.bottom);
    if (SUCCEEDED(result) && !Try_Present_Sprites(game.presenter, source, result)) {
        result = game.presenter.Submit(source);
    }
    if (result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET) {
        Trace_Startup("DX11 device reset requested", result);
        result = game.presenter.Initialize(window);
        if (SUCCEEDED(result) && !Try_Present_Sprites(game.presenter, source, result)) {
            result = game.presenter.Submit(source);
        }
    }
    if (FAILED(result)) {
        if (result != game.lastFailure) Trace_Startup("DX11 present failed", result);
        game.lastFailure = result;
        return false;
    }
    game.lastFailure = S_OK;
    if (!game.presented && result == S_OK) {
        Trace_Startup("DX11 first present", result);
        game.presented = true;
    }
    return true;
}

} // namespace

HRESULT Start_Game_Display(HWND window, int width, int height)
{
    if (display.window || width <= 0 || height <= 0) return E_INVALIDARG;
    const HRESULT result = display.presenter.Initialize(window);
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
    return S_OK;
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
    display.presenter.Reset();
    display.window = nullptr;
    display.lastFailure = S_OK;
    display.presented = false;
    framePending.store(false, std::memory_order_relaxed);
}

void Request_Game_Present() noexcept
{
    // An ongoing stream of cursor updates must not starve child control paints.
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
