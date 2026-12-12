// SPDX-License-Identifier: GPL-3.0-or-later
// Build in an x64 MSVC shell with the same FFmpeg SDK as the game.
// cl /std:c++20 /O2 /MD /EHsc /utf-8 /I"%FFmpeg_ROOT%/include" movie_color_check.cpp /link
//   /LIBPATH:"%FFmpeg_ROOT%/lib" swscale.lib avutil.lib d3dcompiler.lib d3d11.lib
// Run with FFmpeg's bin in PATH and either "warp" or "hardware" as the only argument.
#include "../dx11_movie_color.h"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <cstdio>
#include <cstring>
#include <string>

extern "C" {
#include <libavutil/cpu.h>
#include <libavutil/frame.h>
#include <libswscale/swscale.h>
}

namespace {
using Microsoft::WRL::ComPtr;
constexpr unsigned Side = 512, Layers = 8, Area = Side * Side;

// Each 2x2 block covers all four dither phases for one chroma pair.
// Each plane uses a different luma byte. Test both ranges in the same dispatch.
constexpr char Probe[] = R"(
cbuffer Slice : register(b0) { uint firstY; };
RWBuffer<uint> result : register(u0);
[numthreads(16, 16, 1)]
void Main(uint3 p : SV_DispatchThreadID)
{
    uint y = firstY + p.z, u = p.x >> 1u, v = p.y >> 1u;
    result[p.x + (p.y + p.z * 512u) * 512u] = Movie_RGB565(y, u, v, p.xy)
        | (Movie_RGB565_Full(y, u, v, p.xy) << 16u);
}
)";

struct Reference {
    AVFrame* source = av_frame_alloc();
    AVFrame* target = av_frame_alloc();
    SwsContext* scaler = nullptr;

    ~Reference()
    {
        sws_freeContext(scaler);
        av_frame_free(&source);
        av_frame_free(&target);
    }

    bool Open(bool full)
    {
        if (!source || !target) return false;
        source->format = AV_PIX_FMT_YUV420P;
        target->format = AV_PIX_FMT_RGB565LE;
        source->width = source->height = target->width = target->height = Side;
        if (av_frame_get_buffer(source, 32) < 0 || av_frame_get_buffer(target, 32) < 0) return false;
        for (unsigned y = 0; y < Side / 2; ++y) {
            for (unsigned x = 0; x < Side / 2; ++x) {
                source->data[1][y * source->linesize[1] + x] = static_cast<unsigned char>(x);
                source->data[2][y * source->linesize[2] + x] = static_cast<unsigned char>(y);
            }
        }
        // Match Movie::Pixels, including the unscaled path and separate range flag.
        scaler = sws_getCachedContext(nullptr, Side, Side, AV_PIX_FMT_YUV420P, Side, Side,
            AV_PIX_FMT_RGB565LE, SWS_BILINEAR, nullptr, nullptr, nullptr);
        const auto* matrix = sws_getCoefficients(SWS_CS_ITU601);
        return scaler && sws_setColorspaceDetails(scaler, matrix, full, matrix, 1, 0, 1 << 16, 1 << 16) >= 0;
    }

    bool Compare(const unsigned* actual, unsigned luma, unsigned shift) const
    {
        std::memset(source->data[0], luma, Side * source->linesize[0]);
        if (sws_scale(scaler, source->data, source->linesize, 0, Side,
                target->data, target->linesize) != Side) return false;
        for (unsigned y = 0; y < Side; ++y) {
            auto* row = reinterpret_cast<const unsigned short*>(target->data[0] + y * target->linesize[0]);
            for (unsigned x = 0; x < Side; ++x) {
                const unsigned value = (actual[y * Side + x] >> shift) & 0xffffu;
                if (value == row[x]) continue;
                std::fprintf(stderr, "%s YUV(%u,%u,%u) phase(%u,%u): GPU %04X, sws_scale %04X\n",
                    shift ? "full" : "limited", luma, x / 2, y / 2, x & 1, y & 1, value, row[x]);
                return false;
            }
        }
        return true;
    }
};

bool Check(ID3D11Device& device, ID3D11DeviceContext& context)
{
    Reference limited, full;
    if (!limited.Open(false) || !full.Open(true)) return false;
    const std::string shader = std::string(YR::Display::MovieColorShader) + Probe;
    ComPtr<ID3DBlob> code, errors;
    if (FAILED(D3DCompile(shader.data(), shader.size(), "movie color", nullptr, nullptr, "Main", "cs_5_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors))) {
        if (errors) std::fprintf(stderr, "%s", static_cast<const char*>(errors->GetBufferPointer()));
        return false;
    }
    ComPtr<ID3D11ComputeShader> compute;
    if (FAILED(device.CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(),
            nullptr, &compute))) return false;
    ComPtr<ID3D11Buffer> constants, output, staging;
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = 16;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(device.CreateBuffer(&desc, nullptr, &constants))) return false;
    desc.ByteWidth = Area * Layers * sizeof(unsigned);
    desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    if (FAILED(device.CreateBuffer(&desc, nullptr, &output))) return false;
    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(device.CreateBuffer(&desc, nullptr, &staging))) return false;
    ComPtr<ID3D11UnorderedAccessView> view;
    D3D11_UNORDERED_ACCESS_VIEW_DESC uav{};
    uav.Format = DXGI_FORMAT_R32_UINT;
    uav.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    uav.Buffer.NumElements = Area * Layers;
    if (FAILED(device.CreateUnorderedAccessView(output.Get(), &uav, &view))) return false;
    context.CSSetShader(compute.Get(), nullptr, 0);
    context.CSSetConstantBuffers(0, 1, constants.GetAddressOf());
    for (unsigned first = 0; first < 256; first += Layers) {
        const unsigned data[4]{first};
        context.UpdateSubresource(constants.Get(), 0, nullptr, data, 0, 0);
        context.CSSetUnorderedAccessViews(0, 1, view.GetAddressOf(), nullptr);
        context.Dispatch(Side / 16, Side / 16, Layers);
        ID3D11UnorderedAccessView* none = nullptr;
        context.CSSetUnorderedAccessViews(0, 1, &none, nullptr);
        // Only this off-screen validation needs readback.
        context.CopyResource(staging.Get(), output.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context.Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
        bool ok = true;
        for (unsigned i = 0; ok && i < Layers; ++i) {
            const auto* pixels = static_cast<const unsigned*>(mapped.pData) + Area * i;
            ok = limited.Compare(pixels, first + i, 0) && full.Compare(pixels, first + i, 16);
        }
        context.Unmap(staging.Get(), 0);
        if (!ok) return false;
    }
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2 || (std::strcmp(argv[1], "hardware") && std::strcmp(argv[1], "warp"))) return 2;
    if (!(av_get_cpu_flags() & AV_CPU_FLAG_SSSE3)) {
        std::puts("SKIP: sws_scale uses a different conversion without SSSE3.");
        return 77;
    }
    const bool warp = !std::strcmp(argv[1], "warp");
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    if (FAILED(D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, nullptr,
            0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context))
        || device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) return warp ? 1 : 77;
    if (!Check(*device.Get(), *context.Get())) return 1;
    std::printf("PASS %s: ITU601 limited and full RGB565, 67,108,864 pixel comparisons per range.\n", argv[1]);
    return 0;
}
