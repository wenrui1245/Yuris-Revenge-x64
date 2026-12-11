// SPDX-License-Identifier: GPL-3.0-or-later
#include "dx11_sprite_raster.h"
#include "dx11_voxel_raster.h"
#include "voxel_raster.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <vector>

#include "always.h"
#include "voxlib.h"

extern "C" {
short VoxelPixelDeltaTable[VOXEL_BITMAP_WIDTH][2];
unsigned char VoxelNormalTranslateTable[VOXEL_PALETTE_SIZE];
unsigned char VoxelPaletteTranslateTable[MAX_PALETTE_LOOKUP_ENTRIES][VOXEL_PALETTE_SIZE];
unsigned char VoxelDrawBuffer[VOXEL_BITMAP_WIDTH * VOXEL_BITMAP_HEIGHT];
}

namespace {

using Microsoft::WRL::ComPtr;
using YR::Display::Dx11SpriteRaster;
using YR::Display::Dx11VoxelRaster;
using YR::Display::SceneRasterMode;
using YR::Display::SpriteRasterCommand;
using YR::Display::SpriteRasterInput;
using YR::Display::SpriteRasterRow;
using YR::Display::VoxelProjectionInput;
using Output = std::array<std::uint8_t, Dx11VoxelRaster::Pixels>;

constexpr std::uint32_t FixedXY(unsigned x, unsigned y)
{
    return ((y & 0xffff) << 16) | (x & 0xffff);
}

struct Fixture {
    Fixture(unsigned xCount, unsigned yCount, unsigned zCount, bool reverse, bool lighting)
    {
        const unsigned columns = xCount * yCount;
        // Deliberately unaligned tables exercise raw little-endian loads.
        input.startTable = 1;
        input.endTable = input.startTable + columns * 4 + 1;
        input.columnData = input.endTable + columns * 4 + 1;
        data.resize(input.columnData, 0xff);
        input.xCount = xCount;
        input.yCount = yCount;
        input.zCount = zCount;
        input.startIndex = 0;
        input.strideX = 1;
        input.strideY = xCount;
        input.reverse = reverse;
        input.lighting = lighting;
        input.origin = FixedXY(0xfe80, 0x18ff);
        input.stepX = FixedXY(0x0030, 0xfffe);
        input.stepY = FixedXY(0xfe80, 0x0100);
        input.stepZ = FixedXY(0x0180, 0x00e0);
    }

    void AddColumn(unsigned index, std::initializer_list<std::uint8_t> spans)
    {
        const auto begin = static_cast<std::int32_t>(data.size() - input.columnData);
        data.insert(data.end(), spans);
        const auto end = static_cast<std::int32_t>(data.size() - input.columnData - 1);
        std::memcpy(data.data() + input.startTable + 4 * index, &begin, 4);
        std::memcpy(data.data() + input.endTable + 4 * index, &end, 4);
    }

    VoxelProjectionInput View()
    {
        input.bytes = data;
        input.normalShades = VoxelNormalTranslateTable;
        input.palette = {reinterpret_cast<const std::uint8_t*>(&VoxelPaletteTranslateTable), sizeof(VoxelPaletteTranslateTable)};
        return input;
    }

    Output Software() const
    {
        const auto toXY = [](unsigned xy) {
            return Vector3i16{static_cast<unsigned short>(xy), static_cast<unsigned short>(xy >> 16), 0};
        };
        VoxelFuncArgumentStruct args{
            const_cast<unsigned char*>(data.data() + input.startTable),
            const_cast<unsigned char*>(data.data() + input.endTable),
            const_cast<unsigned char*>(data.data() + input.columnData),
            input.startIndex, input.strideX, input.strideY,
            {toXY(input.origin), toXY(input.stepX), toXY(input.stepY), toXY(input.stepZ)},
            static_cast<unsigned char>(input.xCount), static_cast<unsigned char>(input.yCount),
            static_cast<unsigned char>(input.zCount)};
        std::ranges::fill(VoxelDrawBuffer, 0);
        const auto project = input.lighting
            ? (input.reverse ? Draw_Voxel_Reverse_Lighting_Normals_ASM : Draw_Voxel_Regular_Lighting_Normals_ASM)
            : (input.reverse ? Draw_Voxel_Reverse_Normals_ASM : Draw_Voxel_Regular_Normals_ASM);
        project(&args);
        Output result;
        std::ranges::copy(VoxelDrawBuffer, result.begin());
        return result;
    }

    std::vector<std::uint8_t> data;
    VoxelProjectionInput input{};
};

template<class Check>
bool Check_Staging(ID3D11Device& device, ID3D11DeviceContext& context, ID3D11ShaderResourceView& view,
    Check check)
{
    ComPtr<ID3D11Resource> target;
    view.GetResource(target.GetAddressOf());
    ComPtr<ID3D11Buffer> buffer;
    if (FAILED(target.As(&buffer))) return false;

    D3D11_BUFFER_DESC desc{};
    buffer->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.BindFlags = desc.MiscFlags = desc.StructureByteStride = 0;
    ComPtr<ID3D11Buffer> staging;
    if (FAILED(device.CreateBuffer(&desc, nullptr, staging.GetAddressOf()))) return false;
    context.CopyResource(staging.Get(), buffer.Get());
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(context.Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map))) return false;

    const bool matches = check(std::span{static_cast<const std::uint32_t*>(map.pData),
        desc.ByteWidth / sizeof(std::uint32_t)});
    context.Unmap(staging.Get(), 0);
    return matches;
}

bool Compare(ID3D11Device& device, ID3D11DeviceContext& context, ID3D11ShaderResourceView& view,
    std::span<const Output> software)
{
    return Check_Staging(device, context, view, [&](std::span<const std::uint32_t> projected) {
        if (projected.size() < software.size() * Dx11VoxelRaster::Pixels) return false;
        for (std::size_t slot = 0; slot < software.size(); ++slot) {
            for (std::size_t i = 0; i < software[slot].size(); ++i) {
                const unsigned color = projected[slot * Dx11VoxelRaster::Pixels + i] & 255;
                if (color != software[slot][i]) {
                    std::fprintf(stderr, "Slot %zu at (%zu,%zu) returned %u instead of %u\n",
                        slot, i % Dx11VoxelRaster::Width, i / Dx11VoxelRaster::Width, color, software[slot][i]);
                    return false;
                }
            }
        }
        return true;
    });
}

bool CheckProjection(ID3D11Device& device, ID3D11DeviceContext& context)
{
    for (unsigned color = 0; color < VOXEL_PALETTE_SIZE; ++color) {
        VoxelNormalTranslateTable[color] = color;
        for (unsigned shade = 0; shade < MAX_PALETTE_LOOKUP_ENTRIES; ++shade) {
            VoxelPaletteTranslateTable[shade][color] = (color * 3 + shade * 17) & 255;
        }
    }

    Fixture forwards{3, 2, 4, false, true};
    forwards.AddColumn(0, {1, 2, 9, 3, 10, 5, 2, 1, 0, 0});
    forwards.AddColumn(2, {0, 4, 13, 31, 0, 0, 85, 255, 17, 12, 4});
    forwards.AddColumn(3, {0, 0, 0, 0, 2, 20, 2, 40, 2, 2, 2, 0, 0});
    forwards.AddColumn(5, {0, 2, 11, 11, 16, 16}); // truncated

    Fixture backwards{3, 2, 4, true, true};
    backwards.data = forwards.data;
    backwards.input.startIndex = 5;
    backwards.input.strideX = -1;
    backwards.input.strideY = -3;

    Fixture collision{5, 2, 1, false, false};
    collision.input.stepX = collision.input.stepY = collision.input.stepZ = 0;
    collision.input.origin = FixedXY(0xff00, 0xff00);
    collision.AddColumn(0, {0, 1, 50, 10, 1});
    collision.AddColumn(8, {0, 1, 60, 15, 1});
    collision.AddColumn(9, {0, 1, 0, 15, 1});

    Fixture depthLimit{1, 1, 255, false, false};
    depthLimit.AddColumn(0, {254, 1, 73, 0, 1});

    const std::array software{forwards.Software(), backwards.Software(), collision.Software(), depthLimit.Software()};
    const std::array inputs{forwards.View(), backwards.View(), collision.View(), depthLimit.View()};
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        Output replay;
        YR::Display::Replay_Voxel_Projection(inputs[i], replay);
        if (replay != software[i]) {
            std::fprintf(stderr, "Software replay differs from the x64 voxel raster in slot %zu\n", i);
            return false;
        }
    }

    Dx11VoxelRaster raster;
    auto* view = raster.Project(device, context, inputs);
    if (!view || !Compare(device, context, *view, software)) return false;

    Fixture empty{1, 1, 1, false, true};
    const std::array emptyInput{empty.View()};
    const std::array<Output, 1> emptySoftware{empty.Software()};
    view = raster.Project(device, context, emptyInput);
    if (!view || !Compare(device, context, *view, emptySoftware)) return false;

    auto invalid = forwards.View();
    invalid.startTable = static_cast<unsigned>(invalid.bytes.size()) - 1;
    return !raster.Project(device, context, {&invalid, 1});
}

bool CheckScene(ID3D11Device& device, ID3D11DeviceContext& context)
{
    constexpr unsigned width = 8;
    constexpr unsigned height = 4;
    constexpr unsigned voxelX = 23;
    constexpr unsigned voxelY = 41;
    constexpr auto pack = [](unsigned color, unsigned z) { return color | (z << 16); };
    constexpr auto at = [](unsigned x, unsigned y) { return y * width + x; };

    Fixture voxels{1, 2, 5, false, false};
    voxels.input.origin = FixedXY(voxelX << 8, voxelY << 8);
    voxels.input.stepY = FixedXY(0, 0x100);
    voxels.input.stepZ = FixedXY(0x100, 0);
    voxels.AddColumn(0, {0, 5, 15, 0, 22, 0, 0, 0, 33, 0, 55, 0, 5});
    voxels.AddColumn(1, {0, 2, 51, 0, 44, 0, 2});
    const std::array inputs{voxels.View()};

    constexpr std::array commands{
        SpriteRasterCommand{1, 1, 1, 1, 0, 0, 256, 0, 0},
        SpriteRasterCommand{1, 1, 5, 2, 1, 0, 256, 0, 3, SceneRasterMode::Voxel, 0, 0, voxelX, voxelY},
        SpriteRasterCommand{4, 1, 1, 1, 4, 0, 0, 0, 0, SceneRasterMode::Spotlight, 0},
        SpriteRasterCommand{2, 1, 1, 1, 3, 0, 256, 0, 0},
    };
    constexpr std::array rows{
        SpriteRasterRow{0, 1, SpriteRasterRow::FlatDepth, 7},
        SpriteRasterRow{0, 0, SpriteRasterRow::FlatDepth, 12},
        SpriteRasterRow{0, 0, SpriteRasterRow::FlatDepth, 24},
        SpriteRasterRow{1, 1, SpriteRasterRow::FlatDepth, 13},
        SpriteRasterRow{2, 1, SpriteRasterRow::FlatDepth},
    };
    constexpr std::array encoded{0x00800908u};

    std::array<unsigned, 768> tables{};
    tables[31] = 256;
    tables[256 + 8] = 0x00a0;
    tables[256 + 9] = 0x00c0;
    tables[256 + 15] = 0x0100;
    tables[256 + 22] = 0x0200;
    tables[256 + 44] = 0x0080;
    tables[256 + 51] = 0x0300;
    tables[256 + 55] = 0x0500;
    tables[256 + (256 | 33)] = 0x0440;

    std::array<unsigned, width * height> pixels;
    pixels.fill(pack(0x001f, 100));
    pixels[at(5, 1)] = pack(0x001f, 12);
    pixels[at(1, 2)] = pack(0x001f, 24);
    std::array<unsigned, width * height> alpha{};
    alpha[at(4, 1)] = 31;

    auto expected = pixels;
    expected[at(1, 1)] = pack(0x00a0, 7);   // Earlier sprite occludes the voxel.
    expected[at(2, 1)] = pack(0x00c0, 13);  // Later sprite still sees the original Z.
    expected[at(4, 1)] = pack(0x0664, 100); // Spotlight brightens the tinted voxel without changing Z.
    expected[at(2, 2)] = pack(0x0083, 100);

    const SpriteRasterInput scene{width, height, pixels, alpha, commands, rows, encoded, tables, inputs};
    Dx11SpriteRaster raster;
    const auto compare = [&](const SpriteRasterInput& input, const char* label) {
        auto* view = raster.Render(device, context, input);
        if (!view) {
            std::fprintf(stderr, "Could not compose %s\n", label);
            return false;
        }
        return Check_Staging(device, context, *view, [&](std::span<const std::uint32_t> result) {
            if (result.size() < expected.size()) return false;
            for (std::size_t i = 0; i < expected.size(); ++i) {
                if (result[i] != expected[i]) {
                    std::fprintf(stderr, "%s pixel (%zu,%zu) returned %08x instead of %08x\n",
                        label, i % width, i / width, result[i], expected[i]);
                    return false;
                }
            }
            return true;
        });
    };
    if (!compare(scene, "mixed SHP, VXL and spotlight scene")) return false;

    auto voxelOnly = scene;
    voxelOnly.commands = std::span{commands}.subspan(1, 1);
    voxelOnly.bytes = {};
    expected[at(1, 1)] = pack(0x0103, 100);
    expected[at(2, 1)] = pack(0x0203, 100);
    expected[at(4, 1)] = pack(0x0443, 100);
    return compare(voxelOnly, "VXL-only scene");
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    const std::string_view driver = argv[1];
    if (driver != "warp" && driver != "hardware") return 2;
    const bool hardware = driver == "hardware";
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    if (FAILED(D3D11CreateDevice(nullptr, hardware ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP, nullptr,
            0, &level, 1, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf()))) {
        return hardware ? 77 : 1;
    }
    if (!CheckProjection(*device.Get(), *context.Get())) return 1;
    if (!CheckScene(*device.Get(), *context.Get())) return 1;
    std::printf("%s VXL compute matched x64 production raster across 4 layers and atlas clearing\n",
        hardware ? "Hardware D3D11" : "WARP D3D11");
    std::puts("Mixed SHP and VXL composition and VXL-only composition matched expected color and depth");
    return 0;
}
