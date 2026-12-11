// SPDX-License-Identifier: GPL-3.0-or-later
#include "dx11_sprite_raster.h"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <algorithm>
#include <limits>
#include <new>
#include <utility>

namespace YR::Display {
namespace {

using Microsoft::WRL::ComPtr;

constexpr UINT PixelsPerThread = 16;
constexpr UINT GroupWidth = 8;
constexpr UINT GroupHeight = 8;

constexpr char SpriteShader[] = R"(
struct Command {
    int x;
    int y;
    int width;
    int height;
    uint firstRow;
    uint shadeOffset;
    uint paletteOffset;
    int baseZ;
    uint tint;
    uint mode;
    uint depthWrite;
};

static const uint ShadowMode = 1u;
static const uint SpotlightMode = 2u;

struct Row {
    uint rleOffset;
    uint rleSize;
    uint depthOffset;
    int baseZ;
    int leadSkip;
};
cbuffer Batch : register(b0) {
    uint width;
    uint height;
    uint commandCount;
    uint byteCount;
    uint tableCount;
    uint3 padding;
};

StructuredBuffer<uint> alphas : register(t0);
StructuredBuffer<Command> commands : register(t1);
StructuredBuffer<Row> rows : register(t2);
ByteAddressBuffer spriteBytes : register(t3);
StructuredBuffer<uint> tables : register(t4);
RWStructuredBuffer<uint> colorDepth : register(u0);

uint ReadByte(uint index) {
    return (spriteBytes.Load(index & ~3u) >> ((index & 3u) * 8u)) & 255u;
}

uint Brighten565(uint pixel, uint mask) {
    uint factor = 256u + mask;
    uint red = min(31u, (((pixel >> 11u) & 31u) * factor) >> 8u);
    uint green = min(63u, (((pixel >> 5u) & 63u) * factor) >> 8u);
    uint blue = min(31u, ((pixel & 31u) * factor) >> 8u);
    return (red << 11u) | (green << 5u) | blue;
}

[numthreads(8, 8, 1)]
void Rasterize(uint3 thread : SV_DispatchThreadID) {
    uint firstX = thread.x * 16u;
    if (firstX >= width || thread.y >= height) return;

    uint lastX = min(firstX + 16u, width);
    uint scanline = thread.y * width;
    for (uint i = 0; i < commandCount; ++i) {
        Command command = commands[i];
        uint row = thread.y - uint(command.y);
        uint x = uint(command.x);
        uint end = min(x + uint(command.width), lastX);
        if (row >= uint(command.height) || x >= lastX || end <= firstX) continue;

        Row data = rows[command.firstRow + row];
        if (data.rleOffset > byteCount || data.rleSize > byteCount - data.rleOffset) return;

        if (command.mode == SpotlightMode) {
            for (uint column = max(x, firstX); column < end; ++column) {
                uint mask = ReadByte(data.rleOffset + (column - x));
                if (mask == 0u) continue;
                uint offset = scanline + column;
                uint packed = colorDepth[offset];
                colorDepth[offset] = (packed & 0xffff0000u) | Brighten565(packed, mask);
            }
            continue;
        }

        bool hasDepthShape = data.depthOffset != 0xffffffffu;
        if (hasDepthShape && (data.depthOffset > byteCount || end - x > byteCount - data.depthOffset)) {
            return;
        }

        uint cursor = data.rleOffset;
        uint rleEnd = cursor + data.rleSize;
        int remaining = data.leadSkip;
        while (remaining > 0) {
            if (cursor == rleEnd) return;
            if (ReadByte(cursor++) != 0u) {
                --remaining;
            } else {
                if (cursor == rleEnd) return;
                remaining -= int(ReadByte(cursor++));
            }
        }

        // Match Skip_Leading_Pixels: leftover transparency advances the target
        // planes. The signed Z shape still begins at its clipped origin.
        uint decodedX = x + uint(-remaining);
        for (uint column = decodedX; column < end;) {
            if (cursor == rleEnd) {
                return;
            }
            uint index = ReadByte(cursor++);
            if (index == 0u) {
                if (cursor == rleEnd) {
                    return;
                }
                column += ReadByte(cursor++);
                continue;
            }
            if (column >= firstX) {
                uint offset = scanline + column;
                uint packed = colorDepth[offset];
                int z = data.baseZ;
                if (hasDepthShape) {
                    int depth = int(ReadByte(data.depthOffset + column - decodedX));
                    if (depth >= 128) depth -= 256;
                    z = command.baseZ - depth;
                }
                if (z < int(packed >> 16)) {
                    uint color;
                    if (command.mode == ShadowMode) {
                        color = ((packed & 65535u) >> 1) & command.tint;
                    } else {
                        uint alpha = alphas[offset];
                        if (alpha >= 256u) {
                            return;
                        }
                        uint tableIndex = index | tables[command.shadeOffset + alpha];
                        if (tableIndex >= tableCount - command.paletteOffset) {
                            return;
                        }
                        color = tables[command.paletteOffset + tableIndex] | command.tint;
                    }
                    uint nextDepth = command.depthWrite != 0u ? (uint(z) << 16) : (packed & 0xffff0000u);
                    colorDepth[offset] = nextDepth | (color & 65535u);
                }
            }
            ++column;
        }
    }
}
)";

struct BatchConstants {
    unsigned width;
    unsigned height;
    unsigned commandCount;
    unsigned byteCount;
    unsigned tableCount;
    unsigned padding[3];
};

static_assert(sizeof(unsigned) == 4 && sizeof(int) == 4);
static_assert(sizeof(SpriteRasterCommand) == 44);
static_assert(static_cast<unsigned>(SpriteRasterMode::Shadow) == 1);
static_assert(static_cast<unsigned>(SpriteRasterMode::Spotlight) == 2);
static_assert(sizeof(SpriteRasterRow) == 20);
static_assert(sizeof(BatchConstants) == 32);

UINT RoundUpGroups(UINT count, UINT groupSize)
{
    return (count + groupSize - 1) / groupSize;
}

UINT NextCapacity(UINT available, UINT required, UINT maximum)
{
    if (available >= required) return available;
    const UINT extra = (std::min)(available / 2, maximum - available);
    return (std::max)(available + extra, required);
}

struct InputBuffer {
    ComPtr<ID3D11Buffer> buffer;
    ComPtr<ID3D11ShaderResourceView> srv;
    UINT capacity = 0;

    bool Ensure(ID3D11Device& device, UINT elements, UINT stride, bool raw = false)
    {
        if (elements <= capacity) return true;

        const UINT newCapacity = NextCapacity(capacity, elements,
            (std::numeric_limits<UINT>::max)() / stride);
        D3D11_BUFFER_DESC bufferDesc{};
        bufferDesc.ByteWidth = newCapacity * stride;
        bufferDesc.Usage = D3D11_USAGE_DEFAULT;
        bufferDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        bufferDesc.MiscFlags = raw ? D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS
                                  : D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        bufferDesc.StructureByteStride = raw ? 0 : stride;
        ComPtr<ID3D11Buffer> next;
        if (FAILED(device.CreateBuffer(&bufferDesc, nullptr, next.GetAddressOf()))) return false;

        D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc{};
        viewDesc.Format = raw ? DXGI_FORMAT_R32_TYPELESS : DXGI_FORMAT_UNKNOWN;
        viewDesc.ViewDimension = raw ? D3D11_SRV_DIMENSION_BUFFEREX : D3D11_SRV_DIMENSION_BUFFER;
        if (raw) {
            viewDesc.BufferEx.NumElements = newCapacity;
            viewDesc.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
        } else {
            viewDesc.Buffer.NumElements = newCapacity;
        }

        ComPtr<ID3D11ShaderResourceView> nextView;
        if (FAILED(device.CreateShaderResourceView(next.Get(), &viewDesc, nextView.GetAddressOf()))) {
            return false;
        }
        buffer = std::move(next);
        srv = std::move(nextView);
        capacity = newCapacity;
        return true;
    }
};

void UploadBuffer(ID3D11DeviceContext& context, ID3D11Buffer& buffer, UINT offset,
    const void* data, UINT bytes)
{
    const D3D11_BOX box{offset, 0, 0, offset + bytes, 1, 1};
    context.UpdateSubresource(&buffer, 0, &box, data, 0, 0);
}

template<class T>
constexpr bool FitsBuffer(std::span<const T> elements)
{
    return elements.size() <= (std::numeric_limits<UINT>::max)() / sizeof(T);
}

bool IsValid(const SpriteRasterInput& input)
{
    if (!input.width || !input.height
        || input.width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION
        || input.height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) return false;

    const auto count = std::size_t(input.width) * input.height;
    if (input.pixels.size() != count || (!input.alpha.empty() && input.alpha.size() != count)
        || !FitsBuffer(input.commands) || !FitsBuffer(input.rows)
        || !FitsBuffer(input.bytes) || !FitsBuffer(input.tables)
        || input.commands.empty() || input.rows.empty() || input.bytes.empty()) return false;

    const auto byteCount = input.bytes.size_bytes();
    for (const auto& command : input.commands) {
        if (command.x < 0 || command.y < 0 || command.width <= 0 || command.height <= 0
            || static_cast<unsigned>(command.x) >= input.width
            || static_cast<unsigned>(command.y) >= input.height
            || static_cast<unsigned>(command.width) > input.width - command.x
            || static_cast<unsigned>(command.height) > input.height - command.y
            || command.firstRow >= input.rows.size()
            || static_cast<unsigned>(command.height) > input.rows.size() - command.firstRow
            || command.mode > SpriteRasterMode::Spotlight || command.depthWrite > 1) return false;
        const bool isSpotlight = command.mode == SpriteRasterMode::Spotlight;
        if (isSpotlight && command.depthWrite != 0) return false;
        if (command.mode == SpriteRasterMode::Lit && (input.alpha.empty()
            || command.shadeOffset >= input.tables.size()
            || input.tables.size() - command.shadeOffset < 256
            || command.paletteOffset >= input.tables.size()
            || input.tables.size() - command.paletteOffset < 256)) return false;
        const auto commandRows = input.rows.subspan(command.firstRow, command.height);
        for (const auto& row : commandRows) {
            if (row.rleOffset >= byteCount || !row.rleSize || row.rleSize > byteCount - row.rleOffset
                || row.leadSkip < 0) return false;
            if (isSpotlight && (row.rleSize != static_cast<unsigned>(command.width)
                || row.depthOffset != SpriteRasterRow::FlatDepth || row.leadSkip != 0)) return false;
            if (row.depthOffset != SpriteRasterRow::FlatDepth
                && (row.depthOffset >= byteCount
                    || static_cast<unsigned>(command.width) > byteCount - row.depthOffset
                    || command.baseZ < (std::numeric_limits<int>::min)() + 127
                    || command.baseZ > (std::numeric_limits<int>::max)() - 128)) return false;
        }
    }
    return true;
}

} // namespace

struct Dx11SpriteRaster::State {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11ComputeShader> shader;
    ComPtr<ID3D11Buffer> constants;
    InputBuffer alpha;
    InputBuffer commands;
    InputBuffer rows;
    InputBuffer bytes;
    InputBuffer tables;
    ComPtr<ID3D11Buffer> colorDepth;
    ComPtr<ID3D11UnorderedAccessView> colorDepthView;
    ComPtr<ID3D11ShaderResourceView> sceneView;
    UINT colorCapacity = 0;

    bool Initialize(ID3D11Device& owner)
    {
        ComPtr<ID3DBlob> shaderBytecode;
        if (FAILED(D3DCompile(SpriteShader, sizeof(SpriteShader) - 1, "DX11 sprite raster",
                nullptr, nullptr, "Rasterize", "cs_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0,
                shaderBytecode.GetAddressOf(), nullptr))
            || FAILED(owner.CreateComputeShader(shaderBytecode->GetBufferPointer(),
                shaderBytecode->GetBufferSize(), nullptr, shader.GetAddressOf()))) return false;

        D3D11_BUFFER_DESC constantDesc{};
        constantDesc.ByteWidth = sizeof(BatchConstants);
        constantDesc.Usage = D3D11_USAGE_DEFAULT;
        constantDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(owner.CreateBuffer(&constantDesc, nullptr, constants.GetAddressOf()))) return false;
        device = &owner;
        return true;
    }

    bool EnsureTarget(UINT elements)
    {
        if (elements <= colorCapacity) return true;

        const UINT capacity = NextCapacity(colorCapacity, elements,
            (std::numeric_limits<UINT>::max)() / sizeof(unsigned));
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = capacity * sizeof(unsigned);
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        desc.StructureByteStride = sizeof(unsigned);

        ComPtr<ID3D11Buffer> nextColor;
        if (FAILED(device->CreateBuffer(&desc, nullptr, nextColor.GetAddressOf()))) return false;

        D3D11_UNORDERED_ACCESS_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_UNKNOWN;
        view.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        view.Buffer.NumElements = capacity;
        ComPtr<ID3D11UnorderedAccessView> nextView;
        if (FAILED(device->CreateUnorderedAccessView(nextColor.Get(), &view, nextView.GetAddressOf()))) {
            return false;
        }

        D3D11_SHADER_RESOURCE_VIEW_DESC shaderView{};
        shaderView.Format = DXGI_FORMAT_UNKNOWN;
        shaderView.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        shaderView.Buffer.NumElements = capacity;
        ComPtr<ID3D11ShaderResourceView> nextScene;
        if (FAILED(device->CreateShaderResourceView(nextColor.Get(), &shaderView, nextScene.GetAddressOf()))) {
            return false;
        }

        colorDepth = std::move(nextColor);
        colorDepthView = std::move(nextView);
        sceneView = std::move(nextScene);
        colorCapacity = capacity;
        return true;
    }

    bool EnsureInputs(const SpriteRasterInput& input)
    {
        const auto elements = static_cast<UINT>(input.pixels.size());
        return EnsureTarget(elements)
            && alpha.Ensure(*device.Get(), static_cast<UINT>(input.alpha.size()), sizeof(unsigned))
            && commands.Ensure(*device.Get(), static_cast<UINT>(input.commands.size()), sizeof(SpriteRasterCommand))
            && rows.Ensure(*device.Get(), static_cast<UINT>(input.rows.size()), sizeof(SpriteRasterRow))
            && bytes.Ensure(*device.Get(), static_cast<UINT>(input.bytes.size()), sizeof(unsigned), true)
            && tables.Ensure(*device.Get(), static_cast<UINT>(input.tables.size()), sizeof(unsigned));
    }
};

Dx11SpriteRaster::Dx11SpriteRaster() = default;
Dx11SpriteRaster::~Dx11SpriteRaster() = default;

ID3D11ShaderResourceView* Dx11SpriteRaster::Render(ID3D11Device& device, ID3D11DeviceContext& context,
    const SpriteRasterInput& input)
{
    if (device.GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0
        || context.GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE
        || !IsValid(input)) return nullptr;

    ComPtr<ID3D11Device> contextDevice;
    context.GetDevice(contextDevice.GetAddressOf());
    if (contextDevice.Get() != &device) return nullptr;

    if (!state || state->device.Get() != &device) {
        std::unique_ptr<State> next(new (std::nothrow) State);
        if (!next || !next->Initialize(device)) return nullptr;
        state = std::move(next);
    }
    auto& batch = *state;
    if (!batch.EnsureInputs(input)) return nullptr;

    const auto targetBytes = static_cast<UINT>(input.pixels.size_bytes());
    UploadBuffer(context, *batch.colorDepth.Get(), 0, input.pixels.data(), targetBytes);
    if (!input.alpha.empty()) {
        UploadBuffer(context, *batch.alpha.buffer.Get(), 0, input.alpha.data(), targetBytes);
    }
    UploadBuffer(context, *batch.commands.buffer.Get(), 0, input.commands.data(), static_cast<UINT>(input.commands.size_bytes()));
    UploadBuffer(context, *batch.rows.buffer.Get(), 0, input.rows.data(), static_cast<UINT>(input.rows.size_bytes()));
    UploadBuffer(context, *batch.bytes.buffer.Get(), 0, input.bytes.data(), static_cast<UINT>(input.bytes.size_bytes()));
    if (!input.tables.empty()) {
        UploadBuffer(context, *batch.tables.buffer.Get(), 0, input.tables.data(), static_cast<UINT>(input.tables.size_bytes()));
    }

    const BatchConstants constants{input.width, input.height,
        static_cast<UINT>(input.commands.size()), static_cast<UINT>(input.bytes.size_bytes()),
        static_cast<UINT>(input.tables.size()), {}};
    context.UpdateSubresource(batch.constants.Get(), 0, nullptr, &constants, 0, 0);

    ID3D11ShaderResourceView* views[] = {
        input.alpha.empty() ? nullptr : batch.alpha.srv.Get(), batch.commands.srv.Get(), batch.rows.srv.Get(),
        batch.bytes.srv.Get(), input.tables.empty() ? nullptr : batch.tables.srv.Get(),
    };
    context.CSSetShader(batch.shader.Get(), nullptr, 0);
    context.CSSetConstantBuffers(0, 1, batch.constants.GetAddressOf());
    context.CSSetShaderResources(0, ARRAYSIZE(views), views);
    context.CSSetUnorderedAccessViews(0, 1, batch.colorDepthView.GetAddressOf(), nullptr);
    context.Dispatch(RoundUpGroups(input.width, GroupWidth * PixelsPerThread),
        RoundUpGroups(input.height, GroupHeight), 1);

    ID3D11UnorderedAccessView* nullUav = nullptr;
    ID3D11ShaderResourceView* nullViews[ARRAYSIZE(views)]{};
    ID3D11Buffer* nullBuffer = nullptr;
    context.CSSetUnorderedAccessViews(0, 1, &nullUav, nullptr);
    context.CSSetShaderResources(0, ARRAYSIZE(nullViews), nullViews);
    context.CSSetConstantBuffers(0, 1, &nullBuffer);
    context.CSSetShader(nullptr, nullptr, 0);

    return SUCCEEDED(device.GetDeviceRemovedReason()) ? batch.sceneView.Get() : nullptr;
}

} // namespace YR::Display
