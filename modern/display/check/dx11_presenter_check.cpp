// SPDX-License-Identifier: GPL-3.0-or-later
#include "../dx11_frame_renderer.h"
#include "../dx11_sprite_raster.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <limits>

#if !defined(_M_X64) && !defined(__x86_64__)
#error Use an x64 compiler for this check.
#endif

namespace {

using Microsoft::WRL::ComPtr;
using namespace YR::Display;

int Fail(const char* message, HRESULT result = E_FAIL)
{
    std::fprintf(stderr, "%s (0x%08lX)\n", message, static_cast<unsigned long>(result));
    return 1;
}

int CompareDraw(Dx11FrameRenderer& renderer, ID3D11Device& device, ID3D11DeviceContext& context,
    UINT width, UINT height, const std::uint32_t* expected, ID3D11ShaderResourceView* scene = nullptr)
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;

    ComPtr<ID3D11Texture2D> rendered;
    HRESULT result = device.CreateTexture2D(&desc, nullptr, rendered.GetAddressOf());
    if (FAILED(result)) return Fail("Create render texture", result);
    ComPtr<ID3D11RenderTargetView> view;
    result = device.CreateRenderTargetView(rendered.Get(), nullptr, view.GetAddressOf());
    if (FAILED(result)) return Fail("Create render target view", result);
    const bool drawn = scene ? renderer.Draw_Sprite_Scene(context, *view.Get(), width, height, *scene, width, height)
                             : renderer.Draw(context, *view.Get(), width, height);
    if (!drawn) return Fail("Draw retained RGB565 frame");

    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staged;
    result = device.CreateTexture2D(&desc, nullptr, staged.GetAddressOf());
    if (FAILED(result)) return Fail("Create staging texture", result);
    context.OMSetRenderTargets(0, nullptr, nullptr);
    context.CopyResource(staged.Get(), rendered.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    result = context.Map(staged.Get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(result)) return Fail("Map rendered pixels", result);
    bool matched = true;
    for (UINT y = 0; y < height; ++y) {
        const auto* actual = reinterpret_cast<const std::uint32_t*>(
            static_cast<const std::byte*>(mapped.pData) + std::size_t(y) * mapped.RowPitch);
        for (UINT x = 0; x < width; ++x) {
            const auto pixel = expected[y * width + x];
            if (pixel != actual[x]) {
                std::fprintf(stderr, "Mismatch at (%u,%u): expected %08X, observed %08X\n",
                    x, y, pixel, actual[x]);
                matched = false;
            }
        }
    }
    context.Unmap(staged.Get(), 0);
    return matched ? 0 : 1;
}

int Check_Read_Only_Depth(Dx11FrameRenderer& renderer, ID3D11Device& device, ID3D11DeviceContext& context)
{
    constexpr unsigned depth = 300u << 16;
    constexpr std::array pixels{depth | 0x001fu, depth | 0xffffu, depth | 0xffffu, depth | 0x001fu, depth};
    constexpr std::array<unsigned, pixels.size()> alpha{};
    constexpr std::array rows{
        SpriteRasterRow{0, 1, SpriteRasterRow::FlatDepth, 100},
        SpriteRasterRow{1, 1, SpriteRasterRow::FlatDepth, 200},
        SpriteRasterRow{0, 1, SpriteRasterRow::FlatDepth, 250},
        SpriteRasterRow{1, 1, SpriteRasterRow::FlatDepth, 300},
    };
    constexpr std::array bytes{0x0201u};
    std::array<unsigned, 512> tables{};
    tables[257] = 0xf800;
    tables[258] = 0x07e0;

    constexpr std::array commands{
        SpriteRasterCommand{0, 0, 1, 1, 0, 0, 256, 0, 0, 0, 0},
        SpriteRasterCommand{0, 0, 1, 1, 1, 0, 256, 0, 0},
        SpriteRasterCommand{1, 0, 1, 1, 0, 0, 0, 0, 0x7bef, 1, 0},
        SpriteRasterCommand{1, 0, 1, 1, 2, 0, 256, 0, 0},
        SpriteRasterCommand{2, 0, 1, 1, 0, 0, 0, 0, 0x7bef, 1, 0},
        SpriteRasterCommand{2, 0, 1, 1, 3, 0, 256, 0, 0},
        SpriteRasterCommand{3, 0, 1, 1, 3, 0, 256, 0, 0, 0, 0},
        SpriteRasterCommand{4, 0, 1, 1, 0, 0, 256, 0, 0},
        SpriteRasterCommand{4, 0, 1, 1, 1, 0, 256, 0, 0, 0, 0},
    };

    Dx11SpriteRaster raster;
    const SpriteRasterInput input{static_cast<unsigned>(pixels.size()), 1, pixels, alpha, commands, rows, bytes, tables};
    auto* output = raster.Render(device, context, input);
    if (!output) return Fail("Render depth-tested foreground sprites");
    constexpr std::array<std::uint32_t, pixels.size()> expected{0xff00ff00, 0xffff0000, 0xff7b7d7b,
        0xff0000ff, 0xffff0000};
    return CompareDraw(renderer, device, context, input.width, input.height, expected.data(), output);
}

int CheckSpritePresentation(Dx11Presenter& presenter, Rgb565FrameView input)
{
    constexpr std::array<unsigned, 6> pixels{0xfffff800, 0xffff07e0, 0xffff001f,
        0xffff0000, 0xffff7bef, 0xffffffff};
    constexpr std::array<unsigned, 6> alpha{};
    constexpr std::array commands{SpriteRasterCommand{1, 1, 1, 1, 0, 0, 256, 5, 0}};
    constexpr std::array rows{SpriteRasterRow{0, 1, 1}};
    constexpr std::array bytes{1u};
    std::array<unsigned, 512> tables{};
    tables[257] = 0x07e0;
    const SpriteRasterInput scene{3, 2, pixels, alpha, commands, rows, bytes, tables};

    HRESULT result = presenter.Submit_Sprite_Scene(scene);
    if (FAILED(result) || result == S_FALSE) return Fail("Submit a GPU-resident scene", result);
    result = presenter.Redraw();
    if (FAILED(result) || result == S_FALSE) return Fail("Redraw a GPU-resident scene", result);

    if (presenter.Resize(0, 0) != S_FALSE || presenter.Redraw() != S_FALSE) {
        return Fail("Suspend a GPU-resident scene");
    }
    result = presenter.Resize(224, 160);
    if (FAILED(result)) return Fail("Restore a GPU-resident scene", result);
    result = presenter.Redraw();
    if (FAILED(result) || result == S_FALSE) return Fail("Redraw a retained GPU-resident scene", result);

    result = presenter.Submit(input);
    if (FAILED(result) || result == S_FALSE) return Fail("Switch back to a software frame", result);
    result = presenter.Redraw();
    if (FAILED(result) || result == S_FALSE) return Fail("Redraw after switching to a software frame", result);
    std::puts("GPU-resident scene retention, suspension, and software-frame switching passed.");
    return 0;
}

int CheckWindowPresenter(Dx11Driver driver, Rgb565FrameView input, bool supportsSprites)
{
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW info{};
    info.lpfnWndProc = DefWindowProcW;
    info.hInstance = instance;
    info.lpszClassName = L"YR_DX11_Check";
    if (!RegisterClassW(&info)) return Fail("Register test window");
    const HWND window = CreateWindowW(info.lpszClassName, L"YR DX11 check", WS_OVERLAPPEDWINDOW,
        0, 0, 256, 192, nullptr, nullptr, instance, nullptr);
    if (!window) return Fail("Create test window");

    const int code = [&] {
        Dx11Presenter presenter;
        if (presenter.Initialize(nullptr, driver) != E_INVALIDARG) return Fail("Reject invalid HWND");
        HRESULT result = presenter.Initialize(window, driver);
        if (FAILED(result)) return Fail("Create flip-model swap chain", result);
        if (presenter.Redraw() != S_FALSE) return Fail("Redraw without a frame");

        if (supportsSprites && CheckSpritePresentation(presenter, input)) return 1;

        result = presenter.Submit(input);
        if (FAILED(result)) return Fail("Submit to HWND", result);
        if (presenter.Resize(0, 0) != S_FALSE || presenter.Redraw() != S_FALSE) {
            return Fail("Suspend presentation at zero client size");
        }
        if (presenter.Submit(input) != S_FALSE) return Fail("Accept frame while suspended");

        for (const UINT width : {128u, 224u, 320u}) {
            result = presenter.Resize(width, 160);
            if (FAILED(result)) return Fail("Resize swap chain", result);
            result = presenter.Redraw();
            if (FAILED(result) || result == S_FALSE) return Fail("Redraw retained frame", result);
        }

        presenter.Reset();
        if (presenter.Submit(input) != E_UNEXPECTED) return Fail("Reject submit after reset");
        result = presenter.Initialize(window, driver);
        if (FAILED(result)) return Fail("Reinitialize on the same HWND", result);
        result = presenter.Submit(input);
        if (FAILED(result)) return Fail("Present after reinitializing", result);
        return 0;
    }();

    DestroyWindow(window);
    UnregisterClassW(info.lpszClassName, instance);
    return code;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2 || (std::strcmp(argv[1], "warp") && std::strcmp(argv[1], "hardware"))) return 2;
    const bool warp = !std::strcmp(argv[1], "warp");
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    HRESULT result = D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE,
        nullptr, D3D11_CREATE_DEVICE_SINGLETHREADED, nullptr, 0, D3D11_SDK_VERSION,
        device.GetAddressOf(), nullptr, context.GetAddressOf());
    if (!warp && FAILED(result)) {
        std::printf("Hardware D3D11 device unavailable (0x%08lX).\n", static_cast<unsigned long>(result));
        return 77;
    }
    if (FAILED(result)) return Fail("Create WARP device", result);

    constexpr std::uint32_t black = 0xff000000;
    constexpr std::uint32_t red = 0xffff0000;
    constexpr std::uint32_t green = 0xff00ff00;
    constexpr std::uint32_t blue = 0xff0000ff;
    constexpr std::uint32_t gray = 0xff7b7d7b;
    constexpr std::uint32_t white = 0xffffffff;
    constexpr std::array expected{red, green, blue, black, gray, white};
    constexpr std::array letterboxed{
        black, red,   red,   green, green, blue,  blue,  black,
        black, red,   red,   green, green, blue,  blue,  black,
        black, black, black, gray,  gray,  white, white, black,
        black, black, black, gray,  gray,  white, white, black,
    };
    // Start on an unaligned address and use an odd pitch. The padding is nonzero.
    constexpr std::array<std::uint8_t, 19> input{
        0xff, 0x00, 0xf8, 0xe0, 0x07, 0x1f, 0x00, 0x55, 0xaa, 0xff,
        0x00, 0x00, 0xef, 0x7b, 0xff, 0xff, 0x55, 0xaa, 0xff,
    };
    auto source = input;
    const Rgb565FrameView view{source.data() + 1, 3, 2, 9};

    Dx11FrameRenderer renderer;
    result = renderer.Initialize(*device.Get());
    if (FAILED(result)) return Fail("Initialize frame renderer", result);
    if (device->GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_0 &&
        Check_Read_Only_Depth(renderer, *device.Get(), *context.Get())) return 1;
    result = renderer.Upload(*device.Get(), *context.Get(), view);
    if (FAILED(result)) return Fail("Upload RGB565 with padded pitch", result);
    source.fill(0);
    if (CompareDraw(renderer, *device.Get(), *context.Get(), 3, 2, expected.data())) return 1;
    if (renderer.Upload(*device.Get(), *context.Get(), {source.data(), 3, 2, 5}) != E_INVALIDARG
        || renderer.Upload(*device.Get(), *context.Get(),
            {source.data(), 3, 3, (std::numeric_limits<std::size_t>::max)()}) != E_INVALIDARG) {
        return Fail("Reject invalid input dimensions and pitch");
    }
    if (CompareDraw(renderer, *device.Get(), *context.Get(), 8, 4, letterboxed.data())) return 1;

    std::puts("RGB565, padded rows, retained image, point sampling and letterboxing passed.");
    const Rgb565FrameView windowInput{input.data() + 1, 3, 2, 9};
    return CheckWindowPresenter(warp ? Dx11Driver::WarpOnly : Dx11Driver::HardwareOnly,
        windowInput, device->GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_0);
}
