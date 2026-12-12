// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "dx11_page.h"
#include "window_viewport.h"
#include <array>

namespace YR::Display {

template<size_t Capacity>
class PagePanelSet {
public:
    HWND Owner() const { return visible ? owner : nullptr; }

    PageCommands* Begin(HWND dialog, HWND control, PanelSlot slot, RECT rect, const void* source)
    {
        if (!dialog || !control || unsigned(slot) >= items.size() || IsRectEmpty(&rect)
            || rect.right - rect.left > 2048 || rect.bottom - rect.top > 2048) return nullptr;
        if (owner != dialog) {
            items = {};
            visible = 0;
            owner = dialog;
        }
        selected = unsigned(slot);
        auto& item = items[selected];
        visible &= ~(1ull << selected);
        item.control = control;
        item.rect = rect;
        item.source = source;
        commands.Clear();
        commands.origin = {rect.left, rect.top};
        return &commands;
    }

    bool Commit(ID3D11Device& device, ID3D11DeviceContext& context)
    {
        if (!owner || !Initialize(device)) return false;
        auto& item = items[selected];
        const auto& r = item.rect;
        if (!item.control || !item.image.Panel(device, context, {r.right - r.left, r.bottom - r.top},
                commands, shared)) return false;
        visible |= 1ull << selected;
        return true;
    }

    // The single-image pause layers each retain their complete source
    // commands. Recreate them without re-entering dialog paint or depending
    // on the MIX files still being open during a save/load operation.
    void Release_Device() noexcept requires (Capacity == 1)
    {
        shared = {};
        shader.Reset();
        geometry.Reset();
        items[0].image = {};
    }

    bool Recreate(ID3D11Device& device, ID3D11DeviceContext& context) requires (Capacity == 1)
    {
        Release_Device();
        if (!visible) return true;
        visible = 0;
        return Commit(device, context);
    }

    bool Remove(HWND window)
    {
        if (!window) return false;
        if (window == owner) {
            owner = nullptr;
            items = {};
            commands = {};
            return std::exchange(visible, 0) != 0;
        }
        // Only visible handles can require a repaint on hide, move or
        // destruction. This avoids a second HWND map on the paint path.
        for (auto bits = visible; bits; bits &= bits - 1) {
            const unsigned slot = std::countr_zero(bits);
            if (items[slot].control == window) {
                items[slot] = {};
                visible &= ~(1ull << slot);
                return true;
            }
        }
        return false;
    }

    bool Has_Preview(HWND dialog, HWND control, const void* source) const noexcept
    {
        const auto& item = items[unsigned(PanelSlot::Preview)];
        return source && dialog == owner && (visible & (1ull << unsigned(PanelSlot::Preview)))
            && item.control == control && item.source == source;
    }

    bool Has_Map_Progress() const noexcept
    {
        constexpr unsigned slot = unsigned(PanelSlot::MapProgress);
        return (visible & (1ull << slot)) && items[slot].source == owner;
    }

    bool Remove_Preview(const void* source)
    {
        auto& item = items[unsigned(PanelSlot::Preview)];
        return source && item.source == source && Remove(item.control);
    }

    std::uint64_t Draw(ID3D11DeviceContext& context, HWND dialog, SIZE client, SIZE logical, const RECT (&cover)[2])
    {
        if (!visible || owner != dialog) return 0;
        const auto vp = WindowPresentation::Fit_Viewport(client, logical);
        if (IsRectEmpty(&vp)) return 0;
        const SIZE extent{vp.right - vp.left, vp.bottom - vp.top};
        context.PSSetShader(shader.Get(), nullptr, 0);
        context.PSSetConstantBuffers(0, 1, geometry.GetAddressOf());
        std::uint64_t drawn = 0;
        // One draw per visible image, restricted to its mapped screen area.
        for (auto bits = visible; bits; bits &= bits - 1) {
            const unsigned slot = std::countr_zero(bits);
            const auto& item = items[slot];
            const RECT r = item.rect;
            const LONG l = Edge(r.left, extent.cx, logical.cx), t = Edge(r.top, extent.cy, logical.cy);
            const LONG w = Edge(r.right, extent.cx, logical.cx) - l, h = Edge(r.bottom, extent.cy, logical.cy) - t;
            if (w <= 0 || h <= 0) continue;
            const D3D11_VIEWPORT area{float(vp.left + l), float(vp.top + t), float(w), float(h), 0, 1};
            context.RSSetViewports(1, &area);
            const Constants values{logical, {vp.left, vp.top}, extent, {r.left, r.top},
                {cover[0], cover[1]}, UINT(r.right - r.left)};
            context.UpdateSubresource(geometry.Get(), 0, nullptr, &values, 0, 0);
            auto* input = item.image.View();
            context.PSSetShaderResources(0, 1, &input);
            context.Draw(3, 0);
            drawn |= 1ull << slot;
        }
        ID3D11ShaderResourceView* empty{};
        context.PSSetShaderResources(0, 1, &empty);
        ID3D11Buffer* none{};
        context.PSSetConstantBuffers(0, 1, &none);
        const D3D11_VIEWPORT restore{float(vp.left), float(vp.top), float(extent.cx), float(extent.cy), 0, 1};
        context.RSSetViewports(1, &restore);
        return drawn;
    }

private:
    static LONG Edge(LONG p, LONG display, LONG logical)
    {
        return LONG((2LL * (std::clamp)(p, 0L, logical) * display + logical - 1) / (2LL * logical));
    }

    struct Item {
        HWND control{};
        RECT rect{};
        const void* source{};
        Dx11Page image;
    };
    struct Constants {
        SIZE logical;
        POINT origin;
        SIZE extent;
        POINT position;
        RECT cover[2];
        UINT width, pad[3];
    };
    static_assert(sizeof(Constants) == 80);
    bool Initialize(ID3D11Device& device)
    {
        if (shader) return true;
        Microsoft::WRL::ComPtr<ID3DBlob> code;
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = sizeof(Constants);
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        return SUCCEEDED(D3DCompile(Source, sizeof(Source) - 1, "Game panel", nullptr, nullptr, "PS", "ps_5_0",
                D3DCOMPILE_ENABLE_STRICTNESS, 0, code.GetAddressOf(), nullptr))
            && SUCCEEDED(device.CreateBuffer(&desc, nullptr, geometry.ReleaseAndGetAddressOf()))
            && SUCCEEDED(device.CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                shader.GetAddressOf()));
    }

    HWND owner{};
    static_assert(Capacity > 0 && Capacity <= 64);
    unsigned selected{};
    std::uint64_t visible{};
    PageCommands commands;
    Dx11Page shared;
    std::array<Item, Capacity> items{};
    Microsoft::WRL::ComPtr<ID3D11Buffer> geometry;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> shader;
    static constexpr char Source[] = R"(
StructuredBuffer<uint> pixels : register(t0);
cbuffer Geometry : register(b0) {
    uint2 logical, origin, extent;
    int2 topLeft;
    int4 cover[2];
    uint width;
};
bool Inside(int2 p, int4 rect) { return all(p >= rect.xy) && all(p < rect.zw); }
float4 PS(float4 position : SV_POSITION) : SV_TARGET {
    uint2 client = uint2(position.xy) - origin;
    int2 p = int2(((client * 2u + 1u) * logical) / (extent * 2u));
    if (Inside(p, cover[0]) || Inside(p, cover[1])) discard;
    uint2 local = uint2(p - topLeft);
    uint word = pixels[local.y * width + local.x];
    if (word > 65535u) discard;
    uint3 rgb = uint3(word >> 11, (word >> 5) & 63u, word & 31u);
    rgb = (rgb << uint3(3, 2, 3)) | (rgb >> uint3(2, 4, 2));
    return float4(float3(rgb) / 255.0f, 1);
}
)";
};

using Dx11PagePanels = PagePanelSet<unsigned(PanelSlot::Count)>;

} // namespace YR::Display
