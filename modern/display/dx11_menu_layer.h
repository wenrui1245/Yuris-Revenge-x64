// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "game_menu.h"
#include "dx11_menu_paint.h"
#include "trackbar_layout.h"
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
    bool Has_Items() const noexcept { return visible != 0 || !paint.Empty(); }
    bool Has_Backdrop(HWND dialog) const noexcept { return owner == dialog && paint.Has_Backdrop(); }

    unsigned Draw_Backdrop(ID3D11DeviceContext& context, HWND dialog, SIZE client, SIZE logical,
        const RECT (&occlusion)[2]) const
    {
        // A transient strip sits above the shell and below movies, panels
        // and controls. It must never suppress the dialog's normal blits.
        if (owner != dialog || (!paint.Has_Backdrop() && !paint.Has_Transition())) return 0;
        const RECT viewport = WindowPresentation::Fit_Viewport(client, logical);
        if (IsRectEmpty(&viewport)) return 0;
        return paint.Draw(context, logical, viewport, occlusion, true);
    }

    bool Set_Paint(ID3D11DeviceContext& context, HWND dialog, HWND window,
        const MenuPaint& list, MenuPlane plane = MenuPlane::Control)
    {
        if (!dialog || !window || list.failed || (plane == MenuPlane::Backdrop && dialog != window)) return false;
        if (list.finish && (plane != MenuPlane::Transition || list.finish->dialog != dialog)) return false;
        if (dialog == owner) return paint.Set(context, window, list, plane);
        if (list.quads.empty()) return plane != MenuPlane::Transition;
        // Commit an owner change only after its first upload succeeds.
        // The old owner can remain visible if setup of a modal dialog fails.
        if (!paint.Replace(context, window, list, plane)) return false;
        owner = dialog;
        visible = 0;
        gripSize = {};
        numberFont = 0;
        return true;
    }

    void Select(HWND dialog) noexcept
    {
        if (owner == dialog) return;
        owner = dialog;
        paint.Clear();
        visible = 0;
        gripSize = {};
        numberFont = 0;
    }

    bool Has_Grip(HWND dialog) const noexcept { return owner == dialog && gripSize.cx > 0; }

    bool Remove(HWND window) noexcept
    {
        const unsigned before = visible;
        if (window == owner) {
            const bool hadItems = Has_Items();
            Select(nullptr);
            return hadItems;
        }
        // Hide/destroy and software fallback only provide an HWND. Check
        // at most nine visible slots on those events instead of maintaining
        // a second HWND index on every paint.
        for (unsigned pending = visible; pending; pending &= pending - 1) {
            const unsigned slot = std::countr_zero(pending);
            if (items[slot].window == window) visible &= ~(1u << slot);
        }
        return paint.Remove(window) || before != visible;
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

    bool Has_Number_Art(HWND dialog, const void* bitmaps) const noexcept
    {
        return owner == dialog && numberFont && numberFont == reinterpret_cast<std::uintptr_t>(bitmaps);
    }

    bool Upload_Number_Art(ID3D11DeviceContext& context, HWND dialog, const MenuNumberArt& art)
    {
        auto valid = [](const MenuTrackImage& image) {
            return Valid_Size(image.size) && image.pixels && image.pitch >= unsigned(image.size.cx) * 2;
        };
        // Changing a live atlas would also change the other volume controls.
        if (!Has_Grip(dialog) || numberFont || !art.symbols || !art.bitmaps
            || art.stride <= 0 || art.stride > int(MenuTextureLimit)
            || art.height <= 0 || art.height > int(MenuTextureLimit)
            || art.symbolBytes < 1 + art.stride * art.height
            || !valid(art.left) || !valid(art.center) || !valid(art.right)
            || art.left.size.cx > TrackBarLayout::NumberWidth || art.right.size.cx > TrackBarLayout::NumberWidth
            || !digits.Ensure(context, {art.stride, 10 * art.height}, DXGI_FORMAT_R8_UINT)) return false;

        // Once per dialog/device, not per paint. The ten FNT symbols can be
        // non-contiguous. Upload their rows directly to fixed atlas slots to
        // avoid repacking a CPU image or transferring the entire font.
        for (unsigned i = 0; i < digitWidths.size(); ++i) {
            const unsigned index = art.symbols[L'0' + i];
            if (!index || int(index) > art.count) return false;
            const auto* glyph = art.bitmaps + std::size_t(index - 1) * art.symbolBytes;
            if (!*glyph || *glyph > art.stride * 8) return false;
            digitWidths[i] = *glyph;
            const D3D11_BOX box{0, i * art.height, 0, UINT(art.stride), (i + 1) * art.height, 1};
            context.UpdateSubresource(digits.texture.Get(), 0, &box, glyph + 1, art.stride, 0);
        }
        auto upload = [&](Image& image, const MenuTrackImage& source) {
            return image.Upload(context, source.size, DXGI_FORMAT_R16_UINT, source.pixels, source.pitch);
        };
        if (!upload(fieldLeft, art.left) || !upload(fieldCenter, art.center) || !upload(fieldRight, art.right)) return false;
        field = {art.left.size, art.center.size, art.right.size, art.height, TrackBarLayout::NumberWidth};
        fieldHeight = (std::max)(field.center.cy, (std::max)(field.left.cy, field.right.cy));
        numberFont = reinterpret_cast<std::uintptr_t>(art.bitmaps);
        return true;
    }

    bool Set_Track(ID3D11DeviceContext& context, HWND dialog, HWND window, MenuItem item,
        POINT position, const MenuTrack& track, int disabledAlpha, const void* pixels = nullptr, unsigned pitch = 0)
    {
        const unsigned slot = static_cast<unsigned>(item);
        const unsigned index = slot - static_cast<unsigned>(MenuItem::Detail);
        const SIZE size = track.size;
        if (!Has_Grip(dialog) || !window || index >= backgrounds.size()
            || size.cx <= 0 || size.cx > 512 || size.cy <= 0 || size.cy > LONG(MenuTextureLimit)) return false;
        const bool numbered = track.number >= 0;
        const int travelEnd = size.cx - (numbered ? TrackBarLayout::NumberWidth : 0);
        if (track.gripWidth <= 0 || track.gripWidth > travelEnd
            || track.gripLeft < 1 || track.gripLeft > travelEnd - track.gripWidth
            || track.number < -1 || track.number > 10
            || track.backgroundAlpha < -1 || track.backgroundAlpha > 255
            || disabledAlpha < -1 || disabledAlpha > 255) return false;

        RECT rect{position.x - 2, position.y - 2, position.x + size.cx + 2, position.y + size.cy + 2};
        TextLayout text{};
        if (numbered) {
            if (!numberFont || track.spacing < 0 || track.spacing >= field.width
                || track.lineHeight <= 0 || track.lineHeight > int(MenuTextureLimit)) return false;
            // DrawWideText(style 5) centers the advance including the final
            // spacing, and uses the font's line height rather than bitmap height.
            text.firstWidth = digitWidths[track.number == 10 ? 1 : track.number];
            text.secondWidth = track.number == 10 ? digitWidths[0] : 0;
            const int advance = text.firstWidth + track.spacing
                + (text.secondWidth ? text.secondWidth + track.spacing : 0);
            if (advance > field.width - 1) return false; // Wrapped text uses the original renderer.
            text.left = travelEnd + 1 + (field.width - 1 - advance) / 2;
            text.top = (size.cy - track.lineHeight) / 2;
            // The three trof*.pcx pieces start at y = -1 and can extend
            // below the bottom bevel of a short control.
            rect.bottom = (std::max)(rect.bottom, position.y + fieldHeight - 1);
        }
        const auto& previous = items[slot];
        if (pixels) {
            if (pitch < unsigned(size.cx) * 2
                || !backgrounds[index].Upload(context, size, DXGI_FORMAT_R16_UINT, pixels, pitch)) return false;
        } else if (!(visible & (1u << slot)) || previous.window != window || !previous.track.gripLeft
            || previous.rect.left != rect.left || previous.rect.top != rect.top
            || previous.track.size.cx != size.cx || previous.track.size.cy != size.cy
            || previous.track.backgroundAlpha != track.backgroundAlpha) {
            return false;
        }
        Store(slot, window, rect, disabledAlpha, track, text);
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
        if (!Has_Items() || owner != dialog || (paint.Has_Transition() && MenuStripOnly::current == dialog)) return 0;
        const RECT viewport = WindowPresentation::Fit_Viewport(client, logical);
        if (IsRectEmpty(&viewport)) return 0;
        if (!visible) return paint.Draw(context, logical, viewport, occlusion);
        const SIZE extent{viewport.right - viewport.left, viewport.bottom - viewport.top};
        unsigned submitted = 0;
        context.PSSetShader(shader.Get(), nullptr, 0);
        ID3D11Buffer* buffers[]{constants.Get(), palette.Get()};
        context.PSSetConstantBuffers(0, 2, buffers);
        if (numberFont) {
            ID3D11ShaderResourceView* art[]{fieldLeft.view.Get(), fieldCenter.view.Get(),
                fieldRight.view.Get(), digits.view.Get()};
            context.PSSetShaderResources(2, 4, art);
        }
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
                {item.rect.left, item.rect.top}, slot == 0, item.disabledAlpha, gripSize,
                {occlusion[0], occlusion[1]}, item.track, field, item.text};
            context.UpdateSubresource(constants.Get(), 0, nullptr, &data, 0, 0);
            ID3D11ShaderResourceView* views[]{slot == 0 ? decoration.view.Get() : grip.view.Get(), nullptr};
            if (item.track.gripLeft) {
                views[1] = backgrounds[slot - static_cast<unsigned>(MenuItem::Detail)].view.Get();
                submitted |= MenuTrackDrawn;
            }
            context.PSSetShaderResources(0, 2, views);
            context.Draw(3, 0);
            submitted |= 1u << slot;
        }
        const D3D11_VIEWPORT restore{float(viewport.left), float(viewport.top),
            float(extent.cx), float(extent.cy), 0, 1};
        context.RSSetViewports(1, &restore);
        ID3D11ShaderResourceView* noViews[6]{};
        context.PSSetShaderResources(0, numberFont ? 6 : 2, noViews);
        ID3D11Buffer* noBuffers[2]{};
        context.PSSetConstantBuffers(0, 2, noBuffers);
        return submitted | paint.Draw(context, logical, viewport, occlusion);
    }

private:
    using DevicePtr = Microsoft::WRL::ComPtr<ID3D11Device>;

    struct Image {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        UINT width{}, height{};

        bool Ensure(ID3D11DeviceContext& context, SIZE size, DXGI_FORMAT format)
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
            return true;
        }

        bool Upload(ID3D11DeviceContext& context, SIZE size, DXGI_FORMAT format,
            const void* data, UINT pitch)
        {
            if (!Ensure(context, size, format)) return false;
            const D3D11_BOX box{0, 0, 0, UINT(size.cx), UINT(size.cy), 1};
            context.UpdateSubresource(texture.Get(), 0, &box, data, pitch, 0);
            return true;
        }
    };

    struct FieldLayout {
        SIZE left, center, right;
        int glyphHeight, width;
    };
    struct TextLayout {
        int left, top, firstWidth, secondWidth;
    };
    struct Item {
        HWND window;
        RECT rect;
        int disabledAlpha;
        MenuTrack track{};
        TextLayout text{};
    };

    struct Constants {
        SIZE logical;
        POINT origin;
        SIZE extent;
        POINT position;
        UINT indexed;
        int disabledAlpha;
        SIZE gripSize;
        RECT occlusion[2];
        MenuTrack track;
        FieldLayout field;
        TextLayout text;
    };
    static_assert(sizeof(Constants) == 176);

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

    void Store(unsigned slot, HWND window, RECT rect, int disabledAlpha, const MenuTrack& track = {},
        TextLayout text = {}) noexcept
    {
        items[slot] = {window, rect, disabledAlpha, track, text};
        visible |= 1u << slot;
    }

    static constexpr char Shader[] = R"(
Texture2D<uint> artwork : register(t0);
Texture2D<uint> background : register(t1);
Texture2D<uint> fieldLeft : register(t2);
Texture2D<uint> fieldCenter : register(t3);
Texture2D<uint> fieldRight : register(t4);
Texture2D<uint> digits : register(t5);
cbuffer MenuGeometry : register(b0) {
    uint2 logical;
    uint2 origin;
    uint2 extent;
    int2 topLeft;
    uint indexed;
    int disabledAlpha;
    int2 gripSize;
    int4 occlusion[2];
    int2 trackSize;
    int gripLeft;
    int backgroundAlpha;
    uint light, shadow, middle;
    int gripWidth;
    int number;
    uint textColor;
    int lineHeight, spacing;
    int2 leftSize, centerSize, rightSize;
    int glyphHeight, fieldWidth;
    int2 textOrigin;
    int firstWidth, secondWidth;
};
cbuffer MenuPalette : register(b1) { uint4 colors[32]; };

bool Inside(int2 pixel, int4 area) {
    return all(pixel >= area.xy) && all(pixel < area.zw);
}

// The second bevel overwrites the right edge of the first one. With no
// readout its width is -1 and its reversed inner line changes two corners.
uint Bevel(int2 p, int w) {
    int h = trackSize.y;
    if (p.y == -2) return p.x == w + 1 ? middle : light;
    if (p.y == h + 1) return (p.x == -2 || (number < 0 && p.x == w - 1)) ? middle : shadow;
    if (p.x == -2) return light;
    if (p.x == w + 1) return shadow;
    if (p.y == -1) return p.x == w ? middle : shadow;
    if (p.y == h) return (p.x == -1 || (number < 0 && p.x == w)) ? middle : light;
    return p.x == -1 ? shadow : light;
}

bool TextPixel(int2 p) {
    int2 q = p - textOrigin;
    if (q.y < 0 || q.y >= glyphHeight || p.y < 0 || p.y > trackSize.y || q.x < 0) return false;
    int digit = number;
    if (q.x >= firstWidth) {
        q.x -= firstWidth + spacing;
        if (q.x < 0 || q.x >= secondWidth) return false;
        digit = 0;
    } else if (number == 10) {
        digit = 1;
    }
    uint bits = digits.Load(int3(q.x >> 3, digit * glyphHeight + q.y, 0));
    return (bits & (128u >> (uint(q.x) & 7u))) != 0u;
}

// SurfaceCache::Draw tiles the middle PCX with a centered source margin.
// Both end caps are opaque blits, with the right cap painted last.
bool FieldPixel(int2 q, out uint color) {
    color = 0;
    if (q.x < 0 || q.x >= fieldWidth || q.y < 0) return false;
    int rightX = q.x - fieldWidth + rightSize.x;
    if (rightX >= 0 && q.y < rightSize.y) {
        color = fieldRight.Load(int3(rightX, q.y, 0));
    } else if (all(q < leftSize)) {
        color = fieldLeft.Load(int3(q, 0));
    } else if (q.y < centerSize.y) {
        int margin = max(centerSize.x - fieldWidth, 0) / 2;
        color = fieldCenter.Load(int3((q.x + margin) % centerSize.x, q.y, 0));
    } else return false;
    return true;
}

float4 PS(float4 position : SV_POSITION) : SV_TARGET {
    uint2 client = uint2(position.xy) - origin;
    int2 pixel = int2(((client * 2u + 1u) * logical) / (2u * extent));
    if (Inside(pixel, occlusion[0]) || Inside(pixel, occlusion[1])) discard;
    uint color;
    int alpha = disabledAlpha;
    if (gripLeft) {
        int2 p = pixel - topLeft - 2;
        int end = trackSize.x - (number >= 0 ? fieldWidth : 0);
        if (p.y >= trackSize.y + 2) {
            if (!FieldPixel(p - int2(end + 1, -1), color)) discard;
            alpha = -1;
        } else if (number >= 0 && p.x >= end) {
            int2 local = p - int2(end + 2, 0);
            alpha = -1;
            if (TextPixel(p)) {
                color = textColor;
            } else if (local.x < 0 || local.x >= fieldWidth - 2 || p.y < 0 || p.y >= trackSize.y) {
                color = Bevel(local, fieldWidth - 2);
            } else if (!FieldPixel(local + 1, color)) {
                color = background.Load(int3(p, 0));
                alpha = backgroundAlpha;
            }
        } else if (p.x < 0 || p.x >= end - (number < 0 ? 1 : 0) || p.y < 0 || p.y >= trackSize.y) {
            color = Bevel(p, end);
            alpha = -1;
        } else if (p.x >= gripLeft && p.x < gripLeft + gripWidth) {
            // Match DSurface's integer source coordinates for scaled PCX art.
            int2 source = p - int2(gripLeft, 0);
            int2 area = int2(gripWidth, trackSize.y);
            if (any(gripSize != area)) source = source * gripSize / area;
            color = artwork.Load(int3(source, 0));
        } else {
            color = background.Load(int3(p, 0));
            alpha = backgroundAlpha;
        }
    } else {
        color = artwork.Load(int3(pixel - topLeft, 0));
        if (indexed) {
            if (!color) discard;
            uint pair = colors[color >> 3][(color >> 1) & 3u];
            color = (pair >> ((color & 1u) * 16u)) & 65535u;
        }
    }
    uint3 rgb = uint3(color >> 11, (color >> 5) & 63u, color & 31u);
    if (alpha >= 0) rgb = (rgb * uint(255 - alpha)) >> 8;
    rgb = (rgb << uint3(3, 2, 3)) | (rgb >> uint3(2, 4, 2));
    return float4(float3(rgb) / 255.0f, 1.0f);
}
)";

    HWND owner{};
    Dx11MenuPaint paint;
    unsigned visible{};
    SIZE gripSize{};
    bool initialized{};
    std::array<Item, static_cast<unsigned>(MenuItem::Count)> items{};
    std::array<Image, static_cast<unsigned>(MenuItem::Count) - static_cast<unsigned>(MenuItem::Detail)> backgrounds{};
    std::uintptr_t numberFont{};
    std::array<int, 10> digitWidths{};
    FieldLayout field{};
    LONG fieldHeight{};
    Image fieldLeft, fieldCenter, fieldRight, digits;
    Image grip, decoration;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> shader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants, palette;
};

} // namespace YR::Display
