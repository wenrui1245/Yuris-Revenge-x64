// SPDX-License-Identifier: GPL-3.0-or-later
#include "dx11_frame_renderer.h"

#include <d3dcompiler.h>

#include <algorithm>
#include <cstring>
#include <limits>
#include <new>
#include <utility>

namespace YR::Display {
namespace {

using Microsoft::WRL::ComPtr;

constexpr char FrameShader[] = R"(
Texture2D frame : register(t0);
SamplerState nearestSampler : register(s0);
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
    return frame.Sample(nearestSampler, input.uv);
}
)";

HRESULT CompileShader(const char* entry, const char* target, ID3DBlob** shader)
{
    return D3DCompile(FrameShader, sizeof(FrameShader) - 1, "DX11 frame", nullptr, nullptr,
        entry, target, D3DCOMPILE_ENABLE_STRICTNESS, 0, shader, nullptr);
}

std::uint32_t ExpandRgb565(const std::byte* source)
{
    std::uint16_t pixel;
    std::memcpy(&pixel, source, sizeof(pixel));
    const std::uint32_t red = pixel >> 11;
    const std::uint32_t green = (pixel >> 5) & 63;
    const std::uint32_t blue = pixel & 31;
    const auto red8 = (red << 3) | (red >> 2);
    const auto green8 = (green << 2) | (green >> 4);
    const auto blue8 = (blue << 3) | (blue >> 2);
    return 0xff000000u | (red8 << 16) | (green8 << 8) | blue8;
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

    D3D11_SAMPLER_DESC desc{};
    desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    desc.AddressU = desc.AddressV = desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    desc.MaxAnisotropy = 1;
    desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    desc.MaxLOD = D3D11_FLOAT32_MAX;
    return device.CreateSamplerState(&desc, sampler.GetAddressOf());
}

HRESULT Dx11FrameRenderer::Upload(ID3D11Device& device, ID3D11DeviceContext& context,
    Rgb565FrameView frame)
{
    const auto rowBytes = std::size_t(frame.width) * sizeof(std::uint16_t);
    if (!frame.pixels || !frame.width || !frame.height || frame.pitch < rowBytes
        || frame.width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION
        || frame.height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION
        || (frame.height > 1 && frame.pitch > ((std::numeric_limits<std::size_t>::max)() - rowBytes)
            / (frame.height - 1))) {
        return E_INVALIDARG;
    }

    if (frameWidth != frame.width || frameHeight != frame.height) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = frame.width;
        desc.Height = frame.height;
        desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        ComPtr<ID3D11Texture2D> texture;
        HRESULT result = device.CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
        if (FAILED(result)) return result;
        ComPtr<ID3D11ShaderResourceView> view;
        result = device.CreateShaderResourceView(texture.Get(), nullptr, view.GetAddressOf());
        if (FAILED(result)) return result;

        try {
            convertedPixels.resize(std::size_t(frame.width) * frame.height);
        } catch (const std::bad_alloc&) {
            return E_OUTOFMEMORY;
        }
        frameTexture = std::move(texture);
        frameView = std::move(view);
        frameWidth = frame.width;
        frameHeight = frame.height;
    }

    const auto* source = static_cast<const std::byte*>(frame.pixels);
    for (UINT y = 0; y < frameHeight; ++y) {
        const auto* row = source + frame.pitch * y;
        auto* dest = convertedPixels.data() + std::size_t(frameWidth) * y;
        for (UINT x = 0; x < frameWidth; ++x) {
            dest[x] = ExpandRgb565(row + sizeof(std::uint16_t) * x);
        }
    }

    // A previous draw may still bind this texture as an input.
    ID3D11ShaderResourceView* unbind = nullptr;
    context.PSSetShaderResources(0, 1, &unbind);
    context.UpdateSubresource(frameTexture.Get(), 0, nullptr, convertedPixels.data(),
        static_cast<UINT>(frameWidth * sizeof(std::uint32_t)), 0);
    return device.GetDeviceRemovedReason();
}

bool Dx11FrameRenderer::Draw(ID3D11DeviceContext& context, ID3D11RenderTargetView& target,
    UINT width, UINT height) const
{
    if (!frameView || !width || !height) return false;

    constexpr float black[] = {0.0f, 0.0f, 0.0f, 1.0f};
    context.ClearRenderTargetView(&target, black);
    ID3D11RenderTargetView* output = &target;
    context.OMSetRenderTargets(1, &output, nullptr);
    const auto viewport = FitViewport(width, height, frameWidth, frameHeight);
    context.RSSetViewports(1, &viewport);
    context.IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context.VSSetShader(vertexShader.Get(), nullptr, 0);
    context.PSSetShader(pixelShader.Get(), nullptr, 0);
    auto* input = frameView.Get();
    auto* filter = sampler.Get();
    context.PSSetShaderResources(0, 1, &input);
    context.PSSetSamplers(0, 1, &filter);
    context.Draw(3, 0);
    return true;
}

} // namespace YR::Display
