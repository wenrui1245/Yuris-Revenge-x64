// SPDX-License-Identifier: GPL-3.0-or-later
#include "dx11_frame_renderer.h"
#include "gpu_path_trace.h"

#include <d3dcompiler.h>

#include <algorithm>
#include <limits>
#include <utility>

namespace YR::Display {
namespace {

using Microsoft::WRL::ComPtr;

constexpr char FrameShader[] = R"(
Texture2D<float> frame : register(t0);
cbuffer FrameViewport : register(b0) {
    uint2 frameSize;
    uint2 viewportOrigin;
    uint2 viewportSize;
    uint2 padding;
};
struct Vertex {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};
Vertex VS(uint id : SV_VertexID) {
    Vertex output;
    output.uv = float2((id << 1) & 2, id & 2);
    output.position = float4(output.uv.x * 2 - 1, 1 - output.uv.y * 2, 0, 1);
    return output;
}
float4 PS(Vertex input) : SV_TARGET {
    // Match the exact pixel-center mapping used by UI cutouts and sprite
    // scenes. Hardware point samplers round differently near texel edges.
    uint2 pixel = uint2(input.position.xy) - viewportOrigin;
    if (any(frameSize != viewportSize))
        pixel = ((pixel * 2u + 1u) * frameSize) / (viewportSize * 2u);
    uint color = (uint)(frame.Load(int3(pixel, 0)) * 65535.0f + 0.5f);
    uint red = color >> 11;
    uint green = (color >> 5) & 63u;
    uint blue = color & 31u;
    uint3 rgb = uint3((red << 3) | (red >> 2), (green << 2) | (green >> 4),
        (blue << 3) | (blue >> 2));
    return float4(float3(rgb) / 255.0f, 1.0f);
}
)";

constexpr char SpriteSceneShader[] = R"(
StructuredBuffer<uint> packedScene : register(t0);
cbuffer SceneViewport : register(b0) {
    uint2 sceneSize;
    uint2 viewportOrigin;
    uint2 viewportSize;
    uint2 padding;
};

float4 PS(float4 position : SV_POSITION) : SV_TARGET {
    uint2 clientPixel = uint2(position.xy) - viewportOrigin;
    uint2 scenePixel = ((clientPixel * 2u + 1u) * sceneSize) / (viewportSize * 2u);
    uint color = packedScene[scenePixel.y * sceneSize.x + scenePixel.x];
    uint red = (color >> 11) & 31u;
    uint green = (color >> 5) & 63u;
    uint blue = color & 31u;
    uint3 rgb = uint3((red << 3) | (red >> 2), (green << 2) | (green >> 4),
        (blue << 3) | (blue >> 2));
    return float4(float3(rgb) / 255.0f, 1.0f);
}
)";

struct SceneViewportConstants {
    UINT sceneWidth;
    UINT sceneHeight;
    UINT left;
    UINT top;
    UINT width;
    UINT height;
    UINT padding[2];
};

static_assert(sizeof(SceneViewportConstants) == 32);

HRESULT CompileShader(const char* entry, const char* target, ID3DBlob** shader)
{
    return D3DCompile(FrameShader, sizeof(FrameShader) - 1, "DX11 frame", nullptr, nullptr,
        entry, target, D3DCOMPILE_ENABLE_STRICTNESS, 0, shader, nullptr);
}

D3D11_VIEWPORT FitViewport(UINT width, UINT height, UINT sourceWidth, UINT sourceHeight)
{
    UINT scaledWidth = width;
    UINT scaledHeight = height;
    if (std::uint64_t(width) * sourceHeight > std::uint64_t(height) * sourceWidth) {
        scaledWidth = (std::max)(1u, static_cast<UINT>(std::uint64_t(height) * sourceWidth / sourceHeight));
    } else {
        scaledHeight = (std::max)(1u, static_cast<UINT>(std::uint64_t(width) * sourceHeight / sourceWidth));
    }
    return {float((width - scaledWidth) / 2), float((height - scaledHeight) / 2),
        float(scaledWidth), float(scaledHeight), 0.0f, 1.0f};
}

void PrepareDraw(ID3D11DeviceContext& context, ID3D11RenderTargetView& target,
    const D3D11_VIEWPORT& viewport, ID3D11VertexShader* vertex)
{
    constexpr float black[] = {0.0f, 0.0f, 0.0f, 1.0f};
    context.ClearRenderTargetView(&target, black);
    ID3D11RenderTargetView* output = &target;
    context.OMSetRenderTargets(1, &output, nullptr);
    context.RSSetViewports(1, &viewport);
    context.IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context.VSSetShader(vertex, nullptr, 0);
}

} // namespace

HRESULT Dx11FrameRenderer::Initialize(ID3D11Device& device)
{
    ComPtr<ID3DBlob> vertex;
    HRESULT result = CompileShader("VS", "vs_4_0", vertex.GetAddressOf());
    if (FAILED(result)) return result;
    result = device.CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(),
        nullptr, vertexShader.GetAddressOf());
    if (FAILED(result)) return result;

    ComPtr<ID3DBlob> pixel;
    result = CompileShader("PS", "ps_4_0", pixel.GetAddressOf());
    if (FAILED(result)) return result;
    result = device.CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(),
        nullptr, pixelShader.GetAddressOf());
    if (FAILED(result)) return result;

    D3D11_BUFFER_DESC viewportDesc{};
    viewportDesc.ByteWidth = sizeof(SceneViewportConstants);
    viewportDesc.Usage = D3D11_USAGE_DEFAULT;
    viewportDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    result = device.CreateBuffer(&viewportDesc, nullptr, spriteDimensions.GetAddressOf());
    if (FAILED(result)) return result;

    // The normal presenter supports feature level 10. The indexed scene shader
    // is optional, so failure here leaves the software frame presenter active.
    if (device.GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_0) {
        ComPtr<ID3DBlob> spriteCode;
        ComPtr<ID3D11PixelShader> spriteShader;
        if (SUCCEEDED(D3DCompile(SpriteSceneShader, sizeof(SpriteSceneShader) - 1, "DX11 sprite scene",
                nullptr, nullptr, "PS", "ps_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0,
                spriteCode.GetAddressOf(), nullptr))
            && SUCCEEDED(device.CreatePixelShader(spriteCode->GetBufferPointer(),
                spriteCode->GetBufferSize(), nullptr, spriteShader.GetAddressOf()))) {
            spritePixelShader = std::move(spriteShader);
        }
    }
    return S_OK;
}

HRESULT Dx11FrameRenderer::Upload(ID3D11Device& device, ID3D11DeviceContext& context,
    Rgb565FrameView frame, FrameDamage damage, UINT* uploadedPixels)
{
    if (uploadedPixels) *uploadedPixels = 0;
    const auto rowBytes = std::size_t(frame.width) * sizeof(std::uint16_t);
    if (!frame.pixels || !frame.width || !frame.height || frame.pitch < rowBytes
        || frame.width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION
        || frame.height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION
        || (frame.height > 1 && frame.pitch > ((std::numeric_limits<std::size_t>::max)() - rowBytes)
            / (frame.height - 1))) {
        return E_INVALIDARG;
    }

    const auto address = reinterpret_cast<std::uintptr_t>(frame.pixels);
    const bool resized = frameWidth != frame.width || frameHeight != frame.height;
    const bool replaced = resized || sourceAddress != address || sourcePitch != frame.pitch;
    if (!replaced && !damage.edges) {
        Trace_Gpu_Path("base", "redraw");
        return S_OK;
    }
    if (resized) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = frame.width;
        desc.Height = frame.height;
        desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R16_UNORM;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;

        ComPtr<ID3D11Texture2D> texture;
        HRESULT result = device.CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
        if (FAILED(result)) {
            // Clearing is optional. Retain the original upload-only path.
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            result = device.CreateTexture2D(&desc, nullptr, texture.ReleaseAndGetAddressOf());
            if (FAILED(result)) return result;
        }
        ComPtr<ID3D11ShaderResourceView> view;
        result = device.CreateShaderResourceView(texture.Get(), nullptr, view.GetAddressOf());
        if (FAILED(result)) return result;

        frameClear.Reset();
        if (desc.BindFlags & D3D11_BIND_RENDER_TARGET)
            device.CreateRenderTargetView(texture.Get(), nullptr, frameClear.GetAddressOf());
        frameTexture = std::move(texture);
        frameView = std::move(view);
        frameWidth = frame.width;
        frameHeight = frame.height;
    }

    // A previous draw may still bind this texture as an input.
    ID3D11ShaderResourceView* unbind = nullptr;
    context.PSSetShaderResources(0, 1, &unbind);
    const auto valid = [&](RECT r) {
        return r.left < r.right && r.top < r.bottom &&
            UINT(r.right) <= frame.width && UINT(r.bottom) <= frame.height;
    };
    const auto first = damage.First(), second = FrameDamage{damage.second}.First();
    // Validate both before writing either. A new or invalid base always
    // takes one complete transfer, independent of the pending rectangles.
    const bool partial = !replaced && valid(first) && (!damage.second || valid(second));
    const auto upload = [&](RECT r) {
        const D3D11_BOX box{UINT(r.left), UINT(r.top), 0, UINT(r.right), UINT(r.bottom), 1};
        const auto* source = static_cast<const std::byte*>(frame.pixels) +
            frame.pitch * box.top + sizeof(std::uint16_t) * box.left;
        const UINT bytes = (box.right - box.left) * sizeof(std::uint16_t);
        const auto pitch = box.bottom == box.top + 1 ? bytes : frame.pitch;
        if (pitch <= (std::numeric_limits<UINT>::max)()) {
            context.UpdateSubresource(frameTexture.Get(), 0, partial ? &box : nullptr, source, static_cast<UINT>(pitch), 0);
        } else {
            // The frame's size_t pitch can exceed the UINT accepted by D3D11.
            for (UINT y = box.top; y < box.bottom; ++y) {
                const D3D11_BOX row{box.left, y, 0, box.right, y + 1, 1};
                context.UpdateSubresource(frameTexture.Get(), 0, &row, source + pitch * (y - box.top), bytes, 0);
            }
        }
        return (box.right - box.left) * (box.bottom - box.top);
    };
    const bool clear = !replaced && frameClear && damage.Is_Black()
        && damage.edges == FrameDamage::Black(frame.width, frame.height).edges;
    UINT pixels = 0;
    if (clear) {
        constexpr float black[4]{};
        context.ClearRenderTargetView(frameClear.Get(), black);
    } else {
        pixels = upload(partial ? first : RECT{0, 0, LONG(frame.width), LONG(frame.height)});
        if (partial && damage.second) pixels += upload(second);
    }
    if (uploadedPixels) *uploadedPixels = pixels;
    const auto result = device.GetDeviceRemovedReason();
    sourceAddress = SUCCEEDED(result) ? address : 0;
    sourcePitch = frame.pitch;
    Trace_Gpu_Path("base", replaced ? "surface" : clear ? "clear" : partial ? "region" : "unknown",
        0, pixels, result);
    return result;
}

bool Dx11FrameRenderer::Draw(ID3D11DeviceContext& context, ID3D11RenderTargetView& target,
    UINT width, UINT height) const
{
    if (!frameView || !width || !height) return false;

    const auto viewport = FitViewport(width, height, frameWidth, frameHeight);
    const SceneViewportConstants constants{
        frameWidth, frameHeight,
        static_cast<UINT>(viewport.TopLeftX), static_cast<UINT>(viewport.TopLeftY),
        static_cast<UINT>(viewport.Width), static_cast<UINT>(viewport.Height), {},
    };
    context.UpdateSubresource(spriteDimensions.Get(), 0, nullptr, &constants, 0, 0);
    PrepareDraw(context, target, viewport, vertexShader.Get());
    context.PSSetShader(pixelShader.Get(), nullptr, 0);
    auto* input = frameView.Get();
    context.PSSetShaderResources(0, 1, &input);
    context.PSSetConstantBuffers(0, 1, spriteDimensions.GetAddressOf());
    context.Draw(3, 0);
    ID3D11Buffer* nullBuffer = nullptr;
    context.PSSetConstantBuffers(0, 1, &nullBuffer);
    return true;
}

bool Dx11FrameRenderer::Draw_Sprite_Scene(ID3D11DeviceContext& context, ID3D11RenderTargetView& target,
    UINT clientWidth, UINT clientHeight, ID3D11ShaderResourceView& pixels,
    UINT sceneWidth, UINT sceneHeight) const
{
    if (!spritePixelShader || !spriteDimensions || !clientWidth || !clientHeight
        || !sceneWidth || !sceneHeight) return false;

    const auto viewport = FitViewport(clientWidth, clientHeight, sceneWidth, sceneHeight);
    const SceneViewportConstants constants{
        sceneWidth, sceneHeight,
        static_cast<UINT>(viewport.TopLeftX), static_cast<UINT>(viewport.TopLeftY),
        static_cast<UINT>(viewport.Width), static_cast<UINT>(viewport.Height), {},
    };
    context.UpdateSubresource(spriteDimensions.Get(), 0, nullptr, &constants, 0, 0);
    PrepareDraw(context, target, viewport, vertexShader.Get());
    context.PSSetShader(spritePixelShader.Get(), nullptr, 0);
    context.PSSetConstantBuffers(0, 1, spriteDimensions.GetAddressOf());
    auto* input = &pixels;
    context.PSSetShaderResources(0, 1, &input);
    context.Draw(3, 0);

    // A subsequent sprite batch writes the same buffer as a compute UAV.
    ID3D11ShaderResourceView* nullView = nullptr;
    context.PSSetShaderResources(0, 1, &nullView);
    ID3D11Buffer* nullBuffer = nullptr;
    context.PSSetConstantBuffers(0, 1, &nullBuffer);
    return true;
}

} // namespace YR::Display
