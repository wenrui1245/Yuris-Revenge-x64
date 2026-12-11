// SPDX-License-Identifier: GPL-3.0-or-later

#include "dx11_tile_check.h"
#include "display/dx11_sprite_raster.h"
#include "game/gpu_sprite_coverage.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace YR::Display {
namespace {

using Microsoft::WRL::ComPtr;

void Require(HRESULT result, const char* operation)
{
    if (SUCCEEDED(result)) return;
    std::fprintf(stderr, "%s failed (0x%08lx)\n", operation, static_cast<unsigned long>(result));
    std::exit(1);
}

} // namespace

void Check_Terrain_Coverage()
{
    const auto check = [](bool match, const char* caseName) {
        if (match) return;
        std::fprintf(stderr, "Terrain fallback coverage: %s\n", caseName);
        std::exit(1);
    };
    constexpr TerrainRect full{11, 7, TerrainDiamondWidth, TerrainDiamondRows};
    const auto diamond = Prepare_Terrain_Diamond(full.x, full.y, full);
    const TerrainDiamondRow* rectangle = nullptr;

    // The first row covers [39, 43). The next row grows by two pixels per side.
    check(!Scene_Coverage_Overlaps(diamond.bounds, diamond.rows.data(), {38, 7, 1, 1}, rectangle),
        "a rectangle touching the left edge stays deferred");
    check(Scene_Coverage_Overlaps(diamond.bounds, diamond.rows.data(), {39, 7, 1, 1}, rectangle),
        "a one-pixel intersection materializes the diamond");
    check(!Scene_Coverage_Overlaps({43, 7, 1, 1}, rectangle, diamond.bounds, diamond.rows.data()),
        "a rectangle touching the right edge stays deferred");
    check(Scene_Coverage_Overlaps(diamond.bounds, diamond.rows.data(), {38, 7, 1, 2}, rectangle),
        "intersection on a later row materializes the diamond");

    constexpr TerrainRect corner{11, 7, 10, 3};
    const auto empty = Prepare_Terrain_Diamond(full.x, full.y, corner);
    check(!Scene_Coverage_Overlaps(empty.bounds, empty.rows.data(), corner, rectangle),
        "a clipped tile with empty rows stays deferred");

    constexpr TerrainRect separate{51, 32, TerrainDiamondWidth, TerrainDiamondRows};
    const auto lower = Prepare_Terrain_Diamond(separate.x, separate.y, separate);
    check(!Scene_Coverage_Overlaps(diamond.bounds, diamond.rows.data(), lower.bounds, lower.rows.data()),
        "diamonds with overlapping bounds and disjoint spans stay deferred");
    constexpr TerrainRect crossing{43, 19, TerrainDiamondWidth, TerrainDiamondRows};
    const auto neighbor = Prepare_Terrain_Diamond(crossing.x, crossing.y, crossing);
    check(Scene_Coverage_Overlaps(diamond.bounds, diamond.rows.data(), neighbor.bounds, neighbor.rows.data()),
        "diamonds with intersecting spans materialize in dependency order");
}

void Check_Gpu_Terrain_Diamond(const TerrainDiamondCheck& input, bool hardware)
{
    const D3D_FEATURE_LEVEL requested = D3D_FEATURE_LEVEL_11_0;
    const auto driver = hardware ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const HRESULT created = D3D11CreateDevice(nullptr, driver, nullptr, 0, &requested, 1,
        D3D11_SDK_VERSION, &device, nullptr, &context);
    if (hardware && FAILED(created)) {
        std::printf("Hardware feature level 11_0 unavailable (0x%08lx).\n", static_cast<unsigned long>(created));
        std::exit(77);
    }
    Require(created, "Create headless DX11 device");

    const auto byteCount = input.indices.size() + input.depth.size();
    std::vector<unsigned> bytes((byteCount + sizeof(unsigned) - 1) / sizeof(unsigned));
    auto* packed = reinterpret_cast<unsigned char*>(bytes.data());
    std::memcpy(packed, input.indices.data(), input.indices.size());
    if (!input.depth.empty()) {
        std::memcpy(packed + input.indices.size(), input.depth.data(), input.depth.size());
    }

    std::vector<unsigned> tables(input.lightRemap.begin(), input.lightRemap.end());
    std::vector<SpriteRasterCommand> commands;
    std::vector<SpriteRasterRow> rows;
    for (const auto& draw : input.draws) {
        const auto& diamond = draw.diamond;
        const auto bounds = diamond.bounds;
        const auto firstRow = static_cast<unsigned>(rows.size());
        const auto paletteOffset = static_cast<unsigned>(tables.size());
        const auto mode = input.depth.empty() ? SceneRasterMode::Terrain : SceneRasterMode::TerrainDepth;
        commands.push_back({bounds.x, bounds.y, bounds.width, bounds.height, firstRow,
            0, paletteOffset, static_cast<int>(input.baseZ), 0, mode});
        tables.insert(tables.end(), draw.palette.begin(), draw.palette.end());
        for (int y = 0; y < bounds.height; ++y) {
            const auto row = diamond.rows[y];
            const auto depthOffset = input.depth.empty()
                ? SpriteRasterRow::FlatDepth : static_cast<unsigned>(input.indices.size()) + row.sourceOffset;
            rows.push_back({row.sourceOffset, row.pixelCount, depthOffset, 0, 0, row.firstColumn, row.pixelCount});
        }
    }

    Dx11SpriteRaster raster;
    auto* scene = raster.Render(*device.Get(), *context.Get(),
        {input.width, input.height, input.before, input.alpha, commands, rows, bytes, tables});
    if (!scene) Require(E_FAIL, "Render TMP with the shared DX11 scene renderer");

    // Diagnostic readback of the production color/depth buffer.
    ComPtr<ID3D11Resource> resource;
    scene->GetResource(&resource);
    ComPtr<ID3D11Buffer> output;
    Require(resource.As(&output), "Get shared scene buffer");
    D3D11_BUFFER_DESC outputDesc{};
    output->GetDesc(&outputDesc);
    D3D11_BUFFER_DESC stagingDesc{};
    stagingDesc.ByteWidth = outputDesc.ByteWidth;
    stagingDesc.Usage = D3D11_USAGE_STAGING;
    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> staging;
    Require(device->CreateBuffer(&stagingDesc, nullptr, &staging), "Create test readback buffer");
    context->CopyResource(staging.Get(), output.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    Require(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Read test GPU result");
    const auto* result = static_cast<const unsigned*>(mapped.pData);
    for (std::size_t i = 0; i < input.expected.size(); ++i) {
        if (result[i] == input.expected[i]) continue;
        std::fprintf(stderr, "TMP GPU pixel (%zu, %zu) color/depth %08x, software %08x\n",
            i % input.width, i / input.width, result[i], input.expected[i]);
        context->Unmap(staging.Get(), 0);
        std::exit(1);
    }
    context->Unmap(staging.Get(), 0);
}

} // namespace YR::Display
