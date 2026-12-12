// SPDX-License-Identifier: GPL-3.0-or-later
#include "../dx11_frame_renderer.h"
#include "../dx11_menu_layer.h"
#include "../trackbar_layout.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace YR::Display;
using Microsoft::WRL::ComPtr;

namespace {

void Check(bool condition, const char* stage)
{
    if (condition) return;
    std::fprintf(stderr, "%s failed\n", stage);
    std::exit(1);
}

constexpr SIZE Logical{9, 6};
constexpr RECT Decoration{-1, 1, 4, 3};
constexpr std::array<std::uint8_t, 13> Encoded{
    8, 0, 1, 2, 0, 1, 3, 4,
    5, 0, 3, 0, 2,
};
constexpr std::array<std::uint8_t, 10> Decoded{1, 2, 0, 3, 4, 3, 0, 0, 0, 0};
constexpr std::uint16_t BaseColor = 0x3aaf;
constexpr std::array<std::uint16_t, 8> Grip{0xffff, 0x0645, 0, 0xffe0, 0x00a0, 0xf800, 0x5cab, 0x07f8};
constexpr unsigned DisabledAlpha = 117;

std::uint16_t Dim(std::uint16_t color)
{
    const unsigned keep = 255 - DisabledAlpha;
    return std::uint16_t((((color & 0xf800) * keep >> 8) & 0xf800)
        | (((color & 0x07e0) * keep >> 8) & 0x07e0) | ((color & 0x001f) * keep >> 8));
}

std::uint32_t Rgba(std::uint16_t color)
{
    const auto red = std::uint32_t(color >> 11);
    const auto green = std::uint32_t((color >> 5) & 63);
    const auto blue = std::uint32_t(color & 31);
    return 0xff000000 | ((blue << 3 | blue >> 2) << 16) | ((green << 2 | green >> 4) << 8)
        | (red << 3 | red >> 2);
}

bool Contains(RECT rect, POINT point)
{
    return PtInRect(&rect, point) != FALSE;
}

void Compare(ID3D11Device& device, ID3D11DeviceContext& context, Dx11FrameRenderer& frame,
    const Dx11MenuLayer& layer, SIZE client, HWND menu, const RECT (&occlusion)[2],
    const std::array<std::uint16_t, 256>& palette, bool decoration, RECT grip, bool disabled)
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = client.cx;
    desc.Height = client.cy;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target;
    ComPtr<ID3D11RenderTargetView> view;
    Check(SUCCEEDED(device.CreateTexture2D(&desc, nullptr, target.GetAddressOf()))
        && SUCCEEDED(device.CreateRenderTargetView(target.Get(), nullptr, view.GetAddressOf())), "create target");
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> readback;
    Check(SUCCEEDED(device.CreateTexture2D(&desc, nullptr, readback.GetAddressOf())), "create readback");
    Check(frame.Draw(context, *view.Get(), desc.Width, desc.Height), "draw base");
    Check((layer.Draw(context, menu, client, Logical, occlusion) != 0) == (decoration || !IsRectEmpty(&grip)), "draw layer");
    context.OMSetRenderTargets(0, nullptr, nullptr);
    context.CopyResource(readback.Get(), target.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    Check(SUCCEEDED(context.Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped)), "map readback");

    const RECT viewport = WindowPresentation::Fit_Viewport(client, Logical);
    for (LONG y = 0; y < client.cy; ++y) {
        const auto* row = reinterpret_cast<const std::uint32_t*>(
            static_cast<const std::uint8_t*>(mapped.pData) + y * mapped.RowPitch);
        for (LONG x = 0; x < client.cx; ++x) {
            const auto mappedPoint = WindowPresentation::Map_Viewport_Point(viewport, Logical, {x, y});
            std::uint16_t expected = mappedPoint.inside ? BaseColor : 0;
            const POINT p = mappedPoint.logical;
            if (mappedPoint.inside && !Contains(occlusion[0], p) && !Contains(occlusion[1], p)) {
                if (decoration && Contains(Decoration, p)) {
                    const auto index = Decoded[(p.y - Decoration.top) * 5 + p.x - Decoration.left];
                    if (index) expected = palette[index];
                }
                if (Contains(grip, p)) {
                    expected = Grip[(p.y - grip.top) * 4 + p.x - grip.left];
                    if (disabled) expected = Dim(expected);
                }
            }
            if (row[x] != Rgba(expected)) {
                std::fprintf(stderr, "%ld x %ld at (%ld,%ld), got %08x expected %08x\n",
                    client.cx, client.cy, x, y, row[x], Rgba(expected));
                std::exit(2);
            }
        }
    }
    context.Unmap(readback.Get(), 0);
}

} // namespace

int main(int argc, char** argv)
{
    const bool hardware = argc > 1 && std::strcmp(argv[1], "hardware") == 0;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const HRESULT result = D3D11CreateDevice(nullptr, hardware ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP,
        nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf());
    if (hardware && FAILED(result)) return 77;
    Check(SUCCEEDED(result), "create device");

    std::array<std::uint8_t, Decoded.size()> indices{};
    Check(Decode_Menu_Shp_Rows(Encoded.data(), 5, 2, indices.data()) && indices == Decoded, "decode SHP rows");
    constexpr std::uint8_t invalid[]{4, 0, 0, 6};
    Check(!Decode_Menu_Shp_Rows(invalid, 5, 1, indices.data()), "reject oversized SHP run");
    std::array<std::uint16_t, 256> palette{};
    palette[0] = 0xf81f; // The transparent index still skips this color.
    palette[2] = 0x1fbf;
    palette[3] = 0xfffe;
    palette[4] = 0x1234;

    Dx11FrameRenderer frame;
    std::array<std::uint16_t, Logical.cx * Logical.cy> base;
    base.fill(BaseColor);
    Check(SUCCEEDED(frame.Initialize(*device.Get())), "initialize frame");
    Check(SUCCEEDED(frame.Upload(*device.Get(), *context.Get(), {base.data(), Logical.cx, Logical.cy,
        Logical.cx * sizeof(std::uint16_t)})), "upload base");

    // The layer treats handles as identities. No window or desktop is needed.
    const HWND mainMenu = reinterpret_cast<HWND>(1);
    const HWND settings = reinterpret_cast<HWND>(2);
    const HWND decoration = reinterpret_cast<HWND>(3);
    const HWND grip = reinterpret_cast<HWND>(4);
    Dx11MenuLayer layer;
    constexpr RECT overlap[2]{{0, 1, 1, 2}, {3, 2, 4, 4}};
    constexpr RECT clear[2]{};
    constexpr RECT start{2, 2, 6, 4};
    constexpr RECT moved{6, 4, 10, 6};
    Check(layer.Set_Decoration(*context.Get(), mainMenu, decoration, Decoration, Decoded.data(), palette.data()),
        "upload uncompressed decoration");
    Compare(*device.Get(), *context.Get(), frame, layer, {23, 13}, mainMenu, overlap, palette, true, {}, false);
    Check(layer.Set_Decoration(*context.Get(), mainMenu, decoration, Decoration, indices.data(), palette.data()),
        "upload decoded decoration");
    // A presentation without any new control paints preserves the last
    // appearance, as when owner draw stops painting after focus leaves.
    Compare(*device.Get(), *context.Get(), frame, layer, {9, 10}, mainMenu, clear, palette, true, {}, false);
    Compare(*device.Get(), *context.Get(), frame, layer, {5, 3}, settings, clear, palette, false, {}, false);

    Check(layer.Upload_Grip(*context.Get(), settings, {4, 2}, Grip.data(), 8), "upload grip");
    Check(layer.Has_Grip(settings) && !layer.Has_Grip(mainMenu), "replace menu ownership");
    Check(layer.Set_Grip(settings, grip, MenuItem::Scroll, start, -1), "show grip");
    Compare(*device.Get(), *context.Get(), frame, layer, {16, 17}, settings, overlap, palette, false, start, false);
    constexpr TrackBarLayout slider(180, false);
    constexpr LONG sliderLeft = 133;
    constexpr LONG actualGripLeft = sliderLeft + slider.ThumbOffset(1, 1) + 1;
    constexpr RECT fullGrip{actualGripLeft, 86, actualGripLeft + slider.GripWidth, 108};
    constexpr RECT clippedGrip = Clip_Menu_Grip_To_Track(fullGrip, sliderLeft + 180, false);
    static_assert(fullGrip.right == 313 && clippedGrip.right == 312 && clippedGrip.left == 301);
    static_assert(Clip_Menu_Grip_To_Track(fullGrip, sliderLeft + 180, true).right == 313);
    static_assert(Clip_Menu_Grip_To_Track({134, 86, 146, 108}, sliderLeft + 180, false).right == 146);
    Check(layer.Set_Grip(settings, grip, MenuItem::Scroll, Clip_Menu_Grip_To_Track(start, start.right, false), -1),
        "show maximum grip under bevel");
    constexpr RECT beforeBevel{2, 2, 5, 4};
    Compare(*device.Get(), *context.Get(), frame, layer, {16, 17}, settings, clear, palette, false, beforeBevel, false);
    Check(layer.Set_Grip(settings, grip, MenuItem::Scroll, moved, DisabledAlpha), "move and disable grip");
    Compare(*device.Get(), *context.Get(), frame, layer, {21, 17}, settings, clear, palette, false, moved, true);
    Compare(*device.Get(), *context.Get(), frame, layer, {9, 6}, mainMenu, clear, palette, false, {}, false);
    Check(layer.Remove(grip), "remove control");
    Compare(*device.Get(), *context.Get(), frame, layer, {14, 8}, settings, clear, palette, false, {}, false);
    layer.Remove(settings);
    Check(!layer.Owner() && !layer.Has_Grip(settings), "remove dialog");
    std::puts("DX11 menu composition passed");
}
