// SPDX-License-Identifier: GPL-3.0-or-later
#include "dx11_presenter.h"

#include "dx11_frame_renderer.h"
#include "dx11_sprite_raster.h"

#include <dxgi1_4.h>

#include <algorithm>
#include <new>
#include <utility>

namespace YR::Display {
namespace {

using Microsoft::WRL::ComPtr;

HRESULT CreateDevice(Dx11Driver preference, ID3D11Device** device, ID3D11DeviceContext** context)
{
    constexpr D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0,
    };
    const auto create = [&](D3D_DRIVER_TYPE kind) {
        return D3D11CreateDevice(nullptr, kind, nullptr, D3D11_CREATE_DEVICE_SINGLETHREADED | D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels, static_cast<UINT>(sizeof(levels) / sizeof(*levels)), D3D11_SDK_VERSION,
            device, nullptr, context);
    };
    if (preference == Dx11Driver::WarpOnly) return create(D3D_DRIVER_TYPE_WARP);
    const HRESULT result = create(D3D_DRIVER_TYPE_HARDWARE);
    if (FAILED(result) && preference == Dx11Driver::HardwareThenWarp) {
        return create(D3D_DRIVER_TYPE_WARP);
    }
    return result;
}

} // namespace

struct Dx11Presenter::State {
    HRESULT MakeTarget()
    {
        ComPtr<ID3D11Texture2D> backBuffer;
        const HRESULT result = swapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()));
        if (FAILED(result)) return result;
        return device->CreateRenderTargetView(backBuffer.Get(), nullptr, target.GetAddressOf());
    }

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain1> swapChain;
    ComPtr<ID3D11RenderTargetView> target;
    Dx11FrameRenderer renderer;
    Dx11SpriteRaster spriteRaster;
    ID3D11ShaderResourceView* scene = nullptr;
    UINT sceneWidth = 0;
    UINT sceneHeight = 0;
    UINT bufferWidth = 0;
    UINT bufferHeight = 0;
    bool minimized = false;
};

Dx11Presenter::Dx11Presenter() = default;
Dx11Presenter::~Dx11Presenter()
{
    Reset();
}

HRESULT Dx11Presenter::Initialize(HWND window, Dx11Driver driver)
{
    if (!window || !IsWindow(window)) return E_INVALIDARG;
    RECT client{};
    if (!GetClientRect(window, &client)) {
        const DWORD error = GetLastError();
        return error ? HRESULT_FROM_WIN32(error) : E_FAIL;
    }

    // DXGI permits only one flip-model swap chain per HWND.
    Reset();
    std::unique_ptr<State> next(new (std::nothrow) State);
    if (!next) return E_OUTOFMEMORY;
    HRESULT result = CreateDevice(driver, next->device.GetAddressOf(), next->context.GetAddressOf());
    if (FAILED(result)) return result;
    result = next->renderer.Initialize(*next->device.Get());
    if (FAILED(result)) return result;

    ComPtr<IDXGIDevice> dxgiDevice;
    result = next->device.As(&dxgiDevice);
    if (FAILED(result)) return result;
    ComPtr<IDXGIAdapter> adapter;
    result = dxgiDevice->GetAdapter(adapter.GetAddressOf());
    if (FAILED(result)) return result;
    ComPtr<IDXGIFactory2> factory;
    result = adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()));
    if (FAILED(result)) return result;

    next->bufferWidth = static_cast<UINT>((std::max)(1L, client.right));
    next->bufferHeight = static_cast<UINT>((std::max)(1L, client.bottom));
    next->minimized = client.right <= 0 || client.bottom <= 0 || IsIconic(window);
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = next->bufferWidth;
    desc.Height = next->bufferHeight;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

    result = factory->CreateSwapChainForHwnd(next->device.Get(), window, &desc, nullptr, nullptr,
        next->swapChain.GetAddressOf());
    if (FAILED(result)) return result;
    result = factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
    if (FAILED(result)) return result;
    result = next->MakeTarget();
    if (FAILED(result)) return result;
    state = std::move(next);
    return S_OK;
}

HRESULT Dx11Presenter::Resize(std::uint32_t width, std::uint32_t height)
{
    if (!state) return E_UNEXPECTED;
    if (width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) {
        return E_INVALIDARG;
    }
    state->minimized = !width || !height;
    if (state->minimized) return S_FALSE;

    if (width != state->bufferWidth || height != state->bufferHeight) {
        state->context->OMSetRenderTargets(0, nullptr, nullptr);
        state->target.Reset();
        const HRESULT result = state->swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(result)) {
            state->MakeTarget();
            return result;
        }
        state->bufferWidth = width;
        state->bufferHeight = height;
    }
    return state->target ? S_OK : state->MakeTarget();
}

HRESULT Dx11Presenter::Submit(Rgb565FrameView frame)
{
    if (!state) return E_UNEXPECTED;
    const HRESULT result = state->renderer.Upload(*state->device.Get(), *state->context.Get(), frame);
    if (FAILED(result)) return result;
    state->scene = nullptr;
    return Redraw();
}

HRESULT Dx11Presenter::Submit_Sprite_Scene(const SpriteRasterInput& scene)
{
    if (!state) return E_UNEXPECTED;
    state->scene = state->spriteRaster.Render(*state->device.Get(), *state->context.Get(), scene);
    if (!state->scene) {
        const HRESULT reason = state->device->GetDeviceRemovedReason();
        return FAILED(reason) ? reason : E_FAIL;
    }
    state->sceneWidth = scene.width;
    state->sceneHeight = scene.height;
    return Redraw();
}

bool Dx11Presenter::Retains_Sprite_Scene() const noexcept
{
    return state && state->scene;
}

HRESULT Dx11Presenter::Draw_Then_Present(const std::function<HRESULT()>& draw)
{
    if (!state || deferredPresent) return E_UNEXPECTED;

    const auto swapChain = state->swapChain;
    bool ready = false;
    {
        struct DeferPresent {
            bool*& pending;
            ~DeferPresent() { pending = nullptr; }
        } defer{deferredPresent};
        deferredPresent = &ready;

        const HRESULT result = draw();
        if (result != S_OK) return result;
    }
    if (!ready) return S_FALSE;
    if (!state || state->swapChain.Get() != swapChain.Get()) return E_UNEXPECTED;
    return swapChain->Present(1, 0);
}

HRESULT Dx11Presenter::Redraw()
{
    if (!state) return E_UNEXPECTED;
    if (state->minimized) return S_FALSE;
    if (!state->target) return DXGI_ERROR_INVALID_CALL;
    if (state->scene) {
        if (!state->renderer.Draw_Sprite_Scene(*state->context.Get(), *state->target.Get(),
                state->bufferWidth, state->bufferHeight, *state->scene, state->sceneWidth, state->sceneHeight)) {
            return E_FAIL;
        }
    } else if (!state->renderer.Draw(*state->context.Get(), *state->target.Get(),
                   state->bufferWidth, state->bufferHeight)) {
        return S_FALSE;
    }
    if (deferredPresent) {
        const HRESULT result = state->device->GetDeviceRemovedReason();
        *deferredPresent = SUCCEEDED(result);
        return result;
    }
    return state->swapChain->Present(1, 0);
}

bool Dx11Presenter::Get_Device(ID3D11Device*& device, ID3D11DeviceContext*& context) const noexcept
{
    device = state ? state->device.Get() : nullptr;
    context = state ? state->context.Get() : nullptr;
    return device && context;
}

void Dx11Presenter::Reset() noexcept
{
    if (!state) return;
    // Flush deferred destruction so a new flip-model chain can use this HWND.
    state->context->ClearState();
    state->target.Reset();
    state->swapChain.Reset();
    state->context->Flush();
    state.reset();
}

} // namespace YR::Display
