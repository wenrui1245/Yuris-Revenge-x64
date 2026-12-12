// SPDX-License-Identifier: GPL-3.0-or-later
// Included beside the rasterizer's InputBuffer and UploadBuffer helpers.
constexpr char RadarShader[] = R"(
ByteAddressBuffer footprints : register(t0);
RWStructuredBuffer<uint> ground : register(u0);
cbuffer Patch : register(b0) {
    uint2 origin;
    uint2 extent;
    uint pitch;
    uint stride;
    float2 stepSize;
    float inverseArea;
    uint3 unused;
};

uint ReadChannel(uint pos) {
    return (footprints.Load(pos & ~3u) >> ((pos & 3u) * 8u)) & 255u;
}

[numthreads(8, 8, 1)]
void FilterRadar(uint3 tid : SV_DispatchThreadID) {
    if (any(tid.xy >= extent)) return;
    uint2 xy = tid.xy + origin;
    uint i = xy.y * pitch + xy.x;
    uint pos = i * stride * 4u;
    float4 edges = asfloat(footprints.Load4(pos));
    uint size = footprints.Load(pos + 16u);
    uint nx = size & 65535u, ny = size >> 16;
    if (nx > 1024u || ny > 1024u || nx * ny * 3u > (stride - 5u) * 4u) return;
    pos += 20u;
    precise float3 sum = 0;
    for (uint y = 0u; y < ny; ++y) {
        float wy = ny == 1u ? stepSize.y : y == 0u ? edges.z : y + 1u == ny ? edges.w : 1.0f;
        for (uint x = 0u; x < nx; ++x) {
            float wx = nx == 1u ? stepSize.x : x == 0u ? edges.x : x + 1u == nx ? edges.y : 1.0f;
            precise float weight = wx * wy * inverseArea;
            sum += float3(ReadChannel(pos), ReadChannel(pos+1u), ReadChannel(pos+2u)) * weight;
            pos += 3u;
        }
    }
    // The legacy +0.5 is double precision. Compare the fractional part to
    // avoid rounding a value just below a half up during float addition.
    uint3 rgb = min(uint3(sum) + uint3(frac(sum) >= 0.5f), 255u);
    ground[i] = ((rgb.r >> 3u) << 11u) | ((rgb.g >> 2u) << 5u) | (rgb.b >> 3u);
}
)";

struct RadarResources {
    ComPtr<ID3D11ComputeShader> shader;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11UnorderedAccessView> output;
    ComPtr<ID3D11ShaderResourceView> ground;
    InputBuffer footprints, points;
    std::uint64_t terrainRevision{}, dotRevision{};

    struct Patch {
        unsigned left, top, width, height, pitch, stride;
        float dx, dy, invArea;
        unsigned padding[3]{};
    };

    bool Initialize(ID3D11Device& device)
    {
        ComPtr<ID3DBlob> code;
        if (FAILED(D3DCompile(RadarShader, sizeof(RadarShader) - 1, "DX11 radar", nullptr, nullptr,
                "FilterRadar", "cs_5_0", D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_IEEE_STRICTNESS, 0, &code, nullptr)) ||
            FAILED(device.CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                shader.ReleaseAndGetAddressOf()))) return false;
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = sizeof(Patch);
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(device.CreateBuffer(&desc, nullptr, constants.ReleaseAndGetAddressOf()))) return false;
        desc.ByteWidth = 140 * 108 * sizeof(unsigned);
        desc.StructureByteStride = sizeof(unsigned);
        desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        ComPtr<ID3D11Buffer> buffer;
        return SUCCEEDED(device.CreateBuffer(&desc, nullptr, &buffer)) &&
            SUCCEEDED(device.CreateUnorderedAccessView(buffer.Get(), nullptr, output.ReleaseAndGetAddressOf())) &&
            SUCCEEDED(device.CreateShaderResourceView(buffer.Get(), nullptr, ground.ReleaseAndGetAddressOf()));
    }

    static Patch Upload(ID3D11DeviceContext& context, InputBuffer& buffer,
        const RadarLayer& layer, std::uint64_t prior)
    {
        // One contiguous update bounds driver calls even for tall patches.
        // A new device, missed publication or changed map always takes the full input.
        const bool full = !prior || layer.previous != prior;
        const unsigned left = full ? 0 : layer.left, top = full ? 0 : layer.top;
        const unsigned right = full ? layer.width : layer.right, bottom = full ? layer.height : layer.bottom;
        const auto first = (top * layer.width + left) * layer.stride;
        const auto last = ((bottom - 1) * layer.width + right) * layer.stride;
        UploadBuffer(context, *buffer.buffer.Get(), first * 4u, layer.words.data() + first, (last - first) * 4u);
        return {left, top, right - left, bottom - top, layer.width, layer.stride,
            layer.stepX, layer.stepY, layer.inverseArea};
    }

    bool Prepare(ID3D11Device& device, ID3D11DeviceContext& context, const RadarMap& map)
    {
        if (!ground && !Initialize(device)) return false;
        const auto& data = *map.terrain;
        const auto& dots = *map.dots;
        if (data.revision != terrainRevision) {
            if (!footprints.Ensure(device, static_cast<unsigned>(data.words.size()), 4, true)) return false;
            const auto patch = Upload(context, footprints, data, terrainRevision);
            context.UpdateSubresource(constants.Get(), 0, nullptr, &patch, 0, 0);
            context.CSSetShader(shader.Get(), nullptr, 0);
            context.CSSetConstantBuffers(0, 1, constants.GetAddressOf());
            context.CSSetShaderResources(0, 1, footprints.srv.GetAddressOf());
            context.CSSetUnorderedAccessViews(0, 1, output.GetAddressOf(), nullptr);
            context.Dispatch((patch.width + 7) / 8, (patch.height + 7) / 8, 1);
            ID3D11UnorderedAccessView* emptyOutput = nullptr;
            ID3D11ShaderResourceView* emptyInput = nullptr;
            ID3D11Buffer* emptyBuffer = nullptr;
            context.CSSetUnorderedAccessViews(0, 1, &emptyOutput, nullptr);
            context.CSSetShaderResources(0, 1, &emptyInput);
            context.CSSetConstantBuffers(0, 1, &emptyBuffer);
            context.CSSetShader(nullptr, nullptr, 0);
            terrainRevision = data.revision;
        }
        if (dots.revision != dotRevision) {
            if (!points.Ensure(device, static_cast<unsigned>(dots.words.size()), 4)) return false;
            Upload(context, points, dots, dotRevision);
            dotRevision = dots.revision;
        }
        return true;
    }
};
