// SPDX-License-Identifier: GPL-3.0-or-later
#include "dx11_voxel_raster.h"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace YR::Display {
namespace {

using Microsoft::WRL::ComPtr;

constexpr unsigned paletteSize = 32 * 256;
constexpr unsigned normalsSize = 256;
constexpr unsigned maxRawBytes = 32 * 1024 * 1024;

constexpr char shader[] = R"(
cbuffer Projection : register(b0) {
    uint xCount, yCount, zCount, byteCount;
    uint startTable, endTable, columnData, slot;
    uint origin, stepX, stepY, stepZ;
    int startIndex, strideX, strideY;
    uint flags;
    uint normalShades, palette;
    uint2 padding;
};

ByteAddressBuffer packed : register(t0);
RWStructuredBuffer<uint> projected : register(u0);

uint Byte(uint offset) {
    return (packed.Load(offset & ~3u) >> ((offset & 3u) * 8)) & 255u;
}

uint Word(uint offset) {
    uint aligned = offset & ~3u;
    uint shift = (offset & 3u) * 8;
    uint low = packed.Load(aligned);
    if (shift == 0) return low;
    return (low >> shift) | (packed.Load(aligned + 4) << (32 - shift));
}

// The legacy span skip multiplies the two 16-bit components independently.
// The additions between runs, columns and rows carry from X into Y.
uint SkipStep(uint count) {
    return (((stepZ >> 16) * count) << 16) | (((stepZ & 65535u) * count) & 65535u);
}

[numthreads(64, 1, 1)]
void Project(uint3 dispatch : SV_DispatchThreadID) {
    uint lane = dispatch.x;
    if (lane >= xCount * yCount) return;
    uint y = lane / xCount;
    uint x = lane % xCount;
    uint column = uint(startIndex + int(x) * strideX + int(y) * strideY);
    int first = asint(Word(startTable + 4 * column));
    int last = asint(Word(endTable + 4 * column));
    if (first < 0 || last < first || uint(last) >= byteCount - columnData) return;

    bool reverse = (flags & 1u) != 0;
    uint cursor = columnData + uint(reverse ? last : first);
    uint bytesLeft = uint(last - first + 1);
    uint depthLeft = zCount;
    uint position = origin + x * stepX + y * stepY;
    uint order = lane * zCount + 1;
    while (bytesLeft >= 3 && depthLeft > 0) {
        uint count = Byte(cursor + (reverse ? 0u : 1u));
        uint runBytes = count * 2 + 3;
        if (runBytes > bytesLeft) break;
        uint skip = Byte(reverse ? cursor - runBytes + 1 : cursor);
        if (skip + count > depthLeft) break;
        if (!reverse && skip < zCount) position += SkipStep(skip);

        for (uint index = 0; index < count; ++index) {
            uint source = reverse ? cursor - (index + 1) * 2 : cursor + 2 + index * 2;
            uint color = Byte(source);
            if ((flags & 2u) != 0) {
                uint shade = min(Byte(normalShades + Byte(source + 1)), 31u);
                color = Byte(palette + shade * 256 + color);
            }
            uint pixel = ((position >> 16) & 65280u) | ((position >> 8) & 255u);
            // One packed atomic preserves the original last writer when columns
            // project over the same pixel. Zero is also a possible palette index.
            InterlockedMax(projected[slot * 65536 + pixel], (order++ << 8) | color);
            position += stepZ;
        }
        if (reverse && skip < zCount) position += SkipStep(skip);
        cursor = reverse ? cursor - runBytes : cursor + runBytes;
        bytesLeft -= runBytes;
        depthLeft -= skip + count;
    }
}
)";

struct Constants {
    std::uint32_t xCount, yCount, zCount, byteCount;
    std::uint32_t startTable, endTable, columnData, slot;
    std::uint32_t origin, stepX, stepY, stepZ;
    std::int32_t startIndex, strideX, strideY;
    std::uint32_t flags;
    std::uint32_t normalShades, palette;
    std::uint32_t padding[2]{};
};
static_assert(sizeof(Constants) == 80);

bool IsValid(const VoxelProjectionInput& input)
{
    if (!input.xCount || input.xCount > 255 || !input.yCount || input.yCount > 255
        || !input.zCount || input.zCount > 255 || input.bytes.empty()
        || input.bytes.size() > maxRawBytes
        || input.columnData > input.bytes.size()
        || (input.lighting && (input.normalShades.size() != normalsSize || input.palette.size() != paletteSize))) return false;

    const auto columns = static_cast<int>(input.xCount * input.yCount);
    if (input.startIndex < 0 || input.startIndex >= columns || input.strideX < -columns
        || input.strideX > columns || input.strideY < -columns || input.strideY > columns) return false;

    const int xShift = static_cast<int>(input.xCount - 1) * input.strideX;
    const int yShift = static_cast<int>(input.yCount - 1) * input.strideY;
    const int first = input.startIndex + (std::min)(0, xShift) + (std::min)(0, yShift);
    const int last = input.startIndex + (std::max)(0, xShift) + (std::max)(0, yShift);
    const auto tableBytes = static_cast<unsigned>(columns) * 4u;
    return first >= 0 && last < columns
        && input.startTable <= input.bytes.size() && tableBytes <= input.bytes.size() - input.startTable
        && input.endTable <= input.bytes.size() && tableBytes <= input.bytes.size() - input.endTable;
}

} // namespace


bool Is_Valid_Voxel_Projection(const VoxelProjectionInput& input)
{
    return IsValid(input);
}

void Replay_Voxel_Projection(const VoxelProjectionInput& input,
    std::span<std::uint8_t, Dx11VoxelRaster::Pixels> pixels)
{
    std::ranges::fill(pixels, 0);
    if (!IsValid(input)) return;

    const auto word = [&](unsigned offset) {
        // Column table offsets need not be four-byte aligned.
        std::int32_t value;
        std::memcpy(&value, input.bytes.data() + offset, sizeof(value));
        return value;
    };
    const auto advance = [&](unsigned skip) {
        return (((input.stepZ >> 16) * skip) << 16) | ((input.stepZ * skip) & 65535u);
    };
    const auto* data = input.bytes.data() + input.columnData;
    for (unsigned y = 0; y < input.yCount; ++y) {
        for (unsigned x = 0; x < input.xCount; ++x) {
            const auto column = input.startIndex + static_cast<int>(x) * input.strideX
                + static_cast<int>(y) * input.strideY;
            const auto first = word(input.startTable + 4 * column);
            const auto last = word(input.endTable + 4 * column);
            if (first < 0 || last < first || static_cast<unsigned>(last) >= input.bytes.size() - input.columnData) continue;

            int cursor = input.reverse ? last : first;
            int remainingBytes = last - first + 1;
            int remainingDepth = static_cast<int>(input.zCount);
            unsigned position = input.origin + x * input.stepX + y * input.stepY;
            while (remainingBytes >= 3 && remainingDepth > 0) {
                const int count = data[cursor + (input.reverse ? 0 : 1)];
                const int bytes = count * 2 + 3;
                if (bytes > remainingBytes) break;
                const int skip = data[input.reverse ? cursor - bytes + 1 : cursor];
                if (skip + count > remainingDepth) break;
                if (!input.reverse && skip < static_cast<int>(input.zCount)) position += advance(skip);
                for (int index = 0; index < count; ++index) {
                    const int offset = input.reverse ? cursor - (index + 1) * 2 : cursor + 2 + index * 2;
                    unsigned color = data[offset];
                    if (input.lighting) {
                        const unsigned shade = (std::min)(static_cast<unsigned>(input.normalShades[data[offset + 1]]), 31u);
                        color = input.palette[shade * 256 + color];
                    }
                    pixels[((position >> 16) & 0xff00u) | ((position >> 8) & 255u)] = static_cast<std::uint8_t>(color);
                    position += input.stepZ;
                }
                if (input.reverse && skip < static_cast<int>(input.zCount)) position += advance(skip);
                cursor += input.reverse ? -bytes : bytes;
                remainingDepth -= skip + count;
                remainingBytes -= bytes;
            }
        }
    }
}

struct Dx11VoxelRaster::State {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11ComputeShader> kernel;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11Buffer> raw;
    ComPtr<ID3D11ShaderResourceView> rawView;
    ComPtr<ID3D11UnorderedAccessView> output;
    ComPtr<ID3D11ShaderResourceView> outputView;
    unsigned rawCapacity = 0;
    unsigned outputCapacity = 0;
    std::vector<std::uint8_t> upload;

    bool Initialize(ID3D11Device& owner)
    {
        ComPtr<ID3DBlob> bytecode;
        if (FAILED(D3DCompile(shader, sizeof(shader) - 1, "DX11 voxel projection", nullptr, nullptr,
                "Project", "cs_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, bytecode.GetAddressOf(), nullptr))
            || FAILED(owner.CreateComputeShader(bytecode->GetBufferPointer(), bytecode->GetBufferSize(),
                nullptr, kernel.GetAddressOf()))) return false;

        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = sizeof(Constants);
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(owner.CreateBuffer(&desc, nullptr, constants.GetAddressOf()))) return false;
        device = &owner;
        return true;
    }

    bool MakeInput(unsigned size)
    {
        if (size <= rawCapacity) return true;

        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = size;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
        ComPtr<ID3D11Buffer> buffer;
        if (FAILED(device->CreateBuffer(&desc, nullptr, buffer.GetAddressOf()))) return false;

        D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc{};
        viewDesc.Format = DXGI_FORMAT_R32_TYPELESS;
        viewDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
        viewDesc.BufferEx.NumElements = size / 4;
        viewDesc.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
        ComPtr<ID3D11ShaderResourceView> view;
        if (FAILED(device->CreateShaderResourceView(buffer.Get(), &viewDesc, view.GetAddressOf()))) return false;
        raw = std::move(buffer);
        rawView = std::move(view);
        rawCapacity = size;
        return true;
    }

    bool MakeOutput(unsigned elements)
    {
        if (elements <= outputCapacity) return true;

        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = elements * sizeof(unsigned);
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        desc.StructureByteStride = sizeof(unsigned);
        ComPtr<ID3D11Buffer> buffer;
        if (FAILED(device->CreateBuffer(&desc, nullptr, buffer.GetAddressOf()))) return false;

        D3D11_UNORDERED_ACCESS_VIEW_DESC uavDesc{};
        uavDesc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        uavDesc.Buffer.NumElements = elements;
        ComPtr<ID3D11UnorderedAccessView> uav;
        if (FAILED(device->CreateUnorderedAccessView(buffer.Get(), &uavDesc, uav.GetAddressOf()))) return false;

        D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        srvDesc.Buffer.NumElements = elements;
        ComPtr<ID3D11ShaderResourceView> srv;
        if (FAILED(device->CreateShaderResourceView(buffer.Get(), &srvDesc, srv.GetAddressOf()))) return false;
        output = std::move(uav);
        outputView = std::move(srv);
        outputCapacity = elements;
        return true;
    }
};

Dx11VoxelRaster::Dx11VoxelRaster() = default;
Dx11VoxelRaster::~Dx11VoxelRaster() = default;

ID3D11ShaderResourceView* Dx11VoxelRaster::Project(ID3D11Device& device,
    ID3D11DeviceContext& context, std::span<const VoxelProjectionInput> projections)
{
    if (device.GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0
        || context.GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE || projections.empty()
        || projections.size() > MaxLayers || !std::ranges::all_of(projections, IsValid)) return nullptr;

    ComPtr<ID3D11Device> contextDevice;
    context.GetDevice(contextDevice.GetAddressOf());
    if (contextDevice.Get() != &device) return nullptr;

    if (!state || state->device.Get() != &device) {
        auto next = std::make_unique<State>();
        if (!next->Initialize(device)) return nullptr;
        state = std::move(next);
    }

    unsigned bytesRequired = 0;
    for (const auto& projection : projections) {
        const unsigned bytes = static_cast<unsigned>(projection.bytes.size());
        bytesRequired = (std::max)(bytesRequired, (bytes + normalsSize + paletteSize + 3u) & ~3u);
    }
    if (!state->MakeInput(bytesRequired)
        || !state->MakeOutput(static_cast<unsigned>(projections.size()) * Pixels)) return nullptr;

    state->upload.resize(bytesRequired);
    constexpr unsigned clear[4]{};
    context.ClearUnorderedAccessViewUint(state->output.Get(), clear);
    ID3D11Buffer* constants[] = {state->constants.Get()};
    ID3D11ShaderResourceView* source[] = {state->rawView.Get()};
    ID3D11UnorderedAccessView* output[] = {state->output.Get()};
    context.CSSetShader(state->kernel.Get(), nullptr, 0);
    context.CSSetConstantBuffers(0, 1, constants);
    context.CSSetUnorderedAccessViews(0, 1, output, nullptr);

    for (unsigned slot = 0; slot < projections.size(); ++slot) {
        const auto& input = projections[slot];
        auto after = std::ranges::copy(input.bytes, state->upload.begin()).out;
        const auto bytes = static_cast<unsigned>(input.bytes.size());
        unsigned dataSize = bytes;
        if (input.lighting) {
            after = std::ranges::copy(input.normalShades, after).out;
            after = std::ranges::copy(input.palette, after).out;
            dataSize += normalsSize + paletteSize;
        }
        const unsigned wordAligned = (dataSize + 3u) & ~3u;
        std::fill(after, state->upload.begin() + wordAligned, 0);
        const D3D11_BOX region{0, 0, 0, wordAligned, 1, 1};
        context.UpdateSubresource(state->raw.Get(), 0, &region, state->upload.data(), 0, 0);
        const Constants params{input.xCount, input.yCount, input.zCount, bytes,
            input.startTable, input.endTable, input.columnData, slot,
            input.origin, input.stepX, input.stepY, input.stepZ,
            input.startIndex, input.strideX, input.strideY,
            static_cast<unsigned>(input.reverse) | (static_cast<unsigned>(input.lighting) << 1),
            bytes, bytes + normalsSize};
        context.UpdateSubresource(state->constants.Get(), 0, nullptr, &params, 0, 0);
        context.CSSetShaderResources(0, 1, source);
        context.Dispatch((input.xCount * input.yCount + 63u) / 64u, 1, 1);
        ID3D11ShaderResourceView* empty = nullptr;
        context.CSSetShaderResources(0, 1, &empty);
    }
    ID3D11UnorderedAccessView* noOutput = nullptr;
    ID3D11Buffer* noConstants = nullptr;
    context.CSSetUnorderedAccessViews(0, 1, &noOutput, nullptr);
    context.CSSetConstantBuffers(0, 1, &noConstants);
    context.CSSetShader(nullptr, nullptr, 0);
    return state->outputView.Get();
}

} // namespace YR::Display
