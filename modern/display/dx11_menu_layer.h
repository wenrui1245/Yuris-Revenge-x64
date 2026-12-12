// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "game_menu.h"
#include "window_viewport.h"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <array>
#include <bit>
#include <utility>

namespace YR::Display {

// Composes source artwork over the current RGB565 frame, before the cursor.
// The frame renderer has already set a vertex shader and full-screen triangle.
class Dx11MenuLayer {
public:
    HWND Owner() const noexcept { return owner; }
    bool Has_Items() const noexcept { return visible != 0; }

    void Select(HWND dialog) noexcept
    {
        if (owner == dialog) return;
        owner = dialog;
        visible = 0;
        gripSize = {};
    }

    bool Has_Grip(HWND dialog) const noexcept { return owner == dialog && gripSize.cx > 0; }

    bool Remove(HWND window) noexcept
    {
        const unsigned before = visible;
        if (window == owner) {
            Select(nullptr);
            return before != 0;
        }
        // A hide/destroy only provides an HWND. The mask contains at most the
        // seven painted controls, without inspecting the dialog's other children.
        for (unsigned pending = visible; pending; pending &= pending - 1) {
            const unsigned slot = std::countr_zero(pending);
            if (items[slot].window == window) visible &= ~(1u << slot);
        }
        return before != visible;
    }

    bool Upload_Grip(ID3D11DeviceContext& context, HWND dialog, SIZE size,
        const void* pixels, unsigned pitch)
    {
        if (!dialog || !pixels || !Valid_Size(size) || pitch < unsigned(size.cx) * 2
            || !Initialize(context) || !grip.Upload(context, size, DXGI_FORMAT_R16_UINT, pixels, pitch)) return false;
        Select(dialog);
        gripSize = size;
        return true;
    }

    bool Set_Grip(HWND dialog, HWND window, MenuItem item, RECT rect, int disabledAlpha) noexcept
    {
        const unsigned slot = static_cast<unsigned>(item);
        const SIZE size{rect.right - rect.left, rect.bottom - rect.top};
        if (!Has_Grip(dialog) || slot == 0 || slot >= items.size() || !Valid_Size(size)
            || size.cx > gripSize.cx || size.cy > gripSize.cy
            || disabledAlpha < -1 || disabledAlpha > 255) return false;
        Store(slot, window, rect, disabledAlpha);
        return true;
    }

    bool Set_Decoration(ID3D11DeviceContext& context, HWND dialog, HWND window, RECT rect,
        const std::uint8_t* indices, const std::uint16_t* colors)
    {
        const SIZE size{rect.right - rect.left, rect.bottom - rect.top};
        if (!dialog || !indices || !colors || !Valid_Size(size) || !Initialize(context)
            || !decoration.Upload(context, size, DXGI_FORMAT_R8_UINT, indices, size.cx)) return false;
        context.UpdateSubresource(palette.Get(), 0, nullptr, colors, 0, 0);
        Select(dialog);
        Store(0, window, rect, -1);
        return true;
    }

    unsigned Draw(ID3D11DeviceContext& context, HWND dialog, SIZE client, SIZE logical,
        const RECT (&occlusion)[2]) const
    {
        if (!visible || owner != dialog) return 0;
        const RECT viewport = WindowPresentation::Fit_Viewport(client, logical);
        if (IsRectEmpty(&viewport)) return 0;
        const SIZE extent{viewport.right - viewport.left, viewport.bottom - viewport.top};
        unsigned submitted = 0;
        context.PSSetShader(shader.Get(), nullptr, 0);
        ID3D11Buffer* buffers[]{constants.Get(), palette.Get()};
        context.PSSetConstantBuffers(0, 2, buffers);
        // One draw per visible piece. The viewport limits GPU work to the
        // piece's covered pixels, even at non-integer scaling factors.
        for (unsigned pending = visible; pending; pending &= pending - 1) {
            const unsigned slot = std::countr_zero(pending);
            const auto& item = items[slot];
            const LONG left = viewport.left + Edge(item.rect.left, extent.cx, logical.cx);
            const LONG top = viewport.top + Edge(item.rect.top, extent.cy, logical.cy);
            const LONG right = viewport.left + Edge(item.rect.right, extent.cx, logical.cx);
            const LONG bottom = viewport.top + Edge(item.rect.bottom, extent.cy, logical.cy);
            if (left >= right || top >= bottom) continue;
            const D3D11_VIEWPORT area{float(left), float(top), float(right - left), float(bottom - top), 0, 1};
            context.RSSetViewports(1, &area);
            const Constants data{logical, {viewport.left, viewport.top}, extent,
                {item.rect.left, item.rect.top}, slot == 0, item.disabledAlpha, {}, {occlusion[0], occlusion[1]}};
            context.UpdateSubresource(constants.Get(), 0, nullptr, &data, 0, 0);
            auto* view = slot == 0 ? decoration.view.Get() : grip.view.Get();
            context.PSSetShaderResources(0, 1, &view);
            context.Draw(3, 0);
            submitted |= 1u << slot;
        }
        const D3D11_VIEWPORT restore{float(viewport.left), float(viewport.top),
            float(extent.cx), float(extent.cy), 0, 1};
        context.RSSetViewports(1, &restore);
        ID3D11ShaderResourceView* noView = nullptr;
        context.PSSetShaderResources(0, 1, &noView);
        ID3D11Buffer* noBuffers[2]{};
        context.PSSetConstantBuffers(0, 2, noBuffers);
        return submitted;
    }

private:
    using DevicePtr = Microsoft::WRL::ComPtr<ID3D11Device>;

    struct Image {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        UINT width{}, height{};

        bool Upload(ID3D11DeviceContext& context, SIZE size, DXGI_FORMAT format,
            const void* data, UINT pitch)
        {
            if (UINT(size.cx) > width || UINT(size.cy) > height) {
                D3D11_TEXTURE2D_DESC desc{};
                desc.Width = (std::max)(width, std::bit_ceil(UINT(size.cx)));
                desc.Height = (std::max)(height, std::bit_ceil(UINT(size.cy)));
                desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
                desc.Format = format;
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                DevicePtr device;
                context.GetDevice(device.GetAddressOf());
                Image next;
                if (FAILED(device->CreateTexture2D(&desc, nullptr, next.texture.GetAddressOf()))
                    || FAILED(device->CreateShaderResourceView(next.texture.Get(), nullptr, next.view.GetAddressOf()))) return false;
                next.width = desc.Width;
                next.height = desc.Height;
                *this = std::move(next);
            }
            const D3D11_BOX box{0, 0, 0, UINT(size.cx), UINT(size.cy), 1};
            context.UpdateSubresource(texture.Get(), 0, &box, data, pitch, 0);
            return true;
        }
    };

    struct Item {
        HWND window;
        RECT rect;
        int disabledAlpha;
    };

    struct Constants {
        SIZE logical;
        POINT origin;
        SIZE extent;
        POINT position;
        UINT indexed;
        int disabledAlpha;
        UINT padding[2];
        RECT occlusion[2];
    };
    static_assert(sizeof(Constants) == 80);

    bool Initialize(ID3D11DeviceContext& context)
    {
        if (initialized) return shader != nullptr;
        initialized = true;
        DevicePtr device;
        context.GetDevice(device.GetAddressOf());
        Microsoft::WRL::ComPtr<ID3DBlob> code;
        if (FAILED(D3DCompile(Shader, sizeof(Shader) - 1, "DX11 menu", nullptr, nullptr,
            "PS", "ps_4_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, code.GetAddressOf(), nullptr))) return false;
        D3D11_BUFFER_DESC desc{};
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        desc.ByteWidth = sizeof(Constants);
        if (FAILED(device->CreateBuffer(&desc, nullptr, constants.ReleaseAndGetAddressOf()))) return false;
        desc.ByteWidth = 256 * sizeof(std::uint16_t);
        return SUCCEEDED(device->CreateBuffer(&desc, nullptr, palette.ReleaseAndGetAddressOf()))
            && SUCCEEDED(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(),
                nullptr, shader.GetAddressOf()));
    }

    static bool Valid_Size(SIZE size) noexcept
    {
        return size.cx > 0 && size.cy > 0 && size.cx <= LONG(MenuTextureLimit) && size.cy <= LONG(MenuTextureLimit);
    }

    // First client pixel whose center maps to a given logical edge.
    static LONG Edge(LONG edge, LONG display, LONG source) noexcept
    {
        if (edge <= 0) return 0;
        if (edge >= source) return display;
        return LONG((2LL * edge * display + source - 1) / (2LL * source));
    }

    void Store(unsigned slot, HWND window, RECT rect, int disabledAlpha) noexcept
    {
        items[slot] = {window, rect, disabledAlpha};
        visible |= 1u << slot;
    }

    static constexpr char Shader[] = R"(
Texture2D<uint> artwork : register(t0);
cbuffer MenuGeometry : register(b0) {
    uint2 logical;
    uint2 origin;
    uint2 extent;
    int2 topLeft;
    uint indexed;
    int disabledAlpha;
    uint2 padding;
    int4 occlusion[2];
};
cbuffer MenuPalette : register(b1) { uint4 colors[32]; };

bool Inside(int2 pixel, int4 area) {
    return all(pixel >= area.xy) && all(pixel < area.zw);
}

float4 PS(float4 position : SV_POSITION) : SV_TARGET {
    uint2 client = uint2(position.xy) - origin;
    int2 pixel = int2(((client * 2u + 1u) * logical) / (2u * extent));
    if (Inside(pixel, occlusion[0]) || Inside(pixel, occlusion[1])) discard;
    uint color = artwork.Load(int3(pixel - topLeft, 0));
    if (indexed) {
        if (!color) discard;
        uint pair = colors[color >> 3][(color >> 1) & 3u];
        color = (pair >> ((color & 1u) * 16u)) & 65535u;
    }
    uint3 rgb = uint3(color >> 11, (color >> 5) & 63u, color & 31u);
    if (disabledAlpha >= 0) rgb = (rgb * uint(255 - disabledAlpha)) >> 8;
    rgb = (rgb << uint3(3, 2, 3)) | (rgb >> uint3(2, 4, 2));
    return float4(float3(rgb) / 255.0f, 1.0f);
}
)";

    HWND owner{};
    unsigned visible{};
    SIZE gripSize{};
    bool initialized{};
    std::array<Item, static_cast<unsigned>(MenuItem::Count)> items{};
    Image grip, decoration;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> shader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants, palette;
};

} // namespace YR::Display
