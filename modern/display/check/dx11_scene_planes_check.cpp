// SPDX-License-Identifier: GPL-3.0-or-later
#include "../dx11_sprite_raster.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace YR::Display {
void Set_Native_Scene_Plane_Checks(void (*upload)(unsigned bytes) noexcept, bool (*allocate)() noexcept) noexcept;
}

namespace {

using Microsoft::WRL::ComPtr;
using namespace YR::Display;

constexpr unsigned SpriteZ = 100;
constexpr unsigned Unlit = 0xf800;
constexpr unsigned Lit = 0x07e0;
constexpr std::array rows{SpriteRasterRow{0, 1, SpriteRasterRow::FlatDepth, SpriteZ}};
constexpr std::array bytes{1u};
constexpr auto tables = [] {
    std::array<unsigned, 768> table{};
    table[17] = 256;
    table[257] = Unlit;
    table[513] = Lit;
    return table;
}();

std::array<unsigned, 3> uploads{};
unsigned uploadCount = 0;
unsigned allocationCount = 0;
unsigned allocationLimit = 3;

void CountUpload(unsigned size) noexcept
{
    if (uploadCount < uploads.size()) uploads[uploadCount] = size;
    ++uploadCount;
}

bool AllowAllocation() noexcept
{
    return ++allocationCount <= allocationLimit;
}

int Fail(const char* stage, const char* reason)
{
    std::fprintf(stderr, "%s: %s\n", stage, reason);
    return 1;
}

int CheckAllocations(unsigned expected, const char* stage)
{
    if (allocationCount == expected) return 0;
    std::fprintf(stderr, "%s: expected %u allocation attempts, got %u\n", stage, expected, allocationCount);
    return 1;
}

struct Device {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;

    HRESULT Create(D3D_DRIVER_TYPE driver)
    {
        constexpr D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
        return D3D11CreateDevice(nullptr, driver, nullptr, 0, &level, 1, D3D11_SDK_VERSION,
            device.GetAddressOf(), nullptr, context.GetAddressOf());
    }
};

struct Scene {
    Scene(unsigned w, unsigned h, unsigned short colorSeed)
        : width(w), height(h), stride(w + 5), color(stride * h, 0xdead), depth(w * h), alpha(w * h),
          command{static_cast<int>(w) - 2, static_cast<int>(h) - 2, 1, 1, 0, 0, 256, 0, 0,
              SceneRasterMode::LitSprite, 0}
    {
        for (unsigned i = 0; i < depth.size(); ++i) {
            color[i / width * stride + i % width] = static_cast<unsigned short>(colorSeed + i);
            depth[i] = static_cast<unsigned short>(250 + i);
        }
    }

    unsigned PackedBase(unsigned i) const
    {
        return (unsigned(depth[i]) << 16) | color[i / width * stride + i % width];
    }

    SpriteRasterInput Input() const
    {
        return {width, height, {}, {}, std::span(&command, 1), rows, bytes, tables};
    }

    SpriteRasterInput Native(NativeSceneChanges changes) const
    {
        auto input = Input();
        input.planes = {color.data(), stride * sizeof(unsigned short), depth, alpha, changes};
        return input;
    }

    unsigned PlaneBytes() const { return width * height * sizeof(unsigned short); }

    unsigned width;
    unsigned height;
    unsigned stride;
    std::vector<unsigned short> color;
    std::vector<unsigned short> depth;
    std::vector<unsigned short> alpha;
    SpriteRasterCommand command;
};

int CheckPixels(Device& owner, ID3D11ShaderResourceView& view, const Scene& scene, const char* stage)
{
    ComPtr<ID3D11Resource> resource;
    view.GetResource(resource.GetAddressOf());
    ComPtr<ID3D11Buffer> output;
    if (FAILED(resource.As(&output))) return Fail(stage, "query output buffer");
    D3D11_BUFFER_DESC desc{};
    output->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    desc.StructureByteStride = 0;
    ComPtr<ID3D11Buffer> staging;
    if (FAILED(owner.device->CreateBuffer(&desc, nullptr, staging.GetAddressOf()))) return Fail(stage, "create staging buffer");
    owner.context->CopyResource(staging.Get(), output.Get());
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(owner.context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map))) return Fail(stage, "map staging buffer");

    const auto* actual = static_cast<const unsigned*>(map.pData);
    const unsigned sprite = scene.command.y * scene.width + scene.command.x;
    int result = 0;
    for (unsigned i = 0; i < scene.depth.size(); ++i) {
        auto expected = scene.PackedBase(i);
        if (i == sprite && scene.depth[i] > SpriteZ) {
            expected = (expected & 0xffff0000u) | (scene.alpha[i] == 17 ? Lit : Unlit);
        }
        if (actual[i] == expected) continue;
        std::fprintf(stderr, "%s at (%u,%u): expected %08X, got %08X\n", stage,
            i % scene.width, i / scene.width, expected, actual[i]);
        result = 1;
        break;
    }
    owner.context->Unmap(staging.Get(), 0);
    return result;
}

int CheckRender(Dx11SpriteRaster& raster, Device& owner, const Scene& scene,
    const SpriteRasterInput& input, std::initializer_list<unsigned> expected, const char* stage)
{
    uploadCount = 0;
    allocationCount = 0;
    auto* view = raster.Render(*owner.device.Get(), *owner.context.Get(), input);
    if (!view) return Fail(stage, "render failed");
    if (uploadCount != expected.size() || !std::equal(expected.begin(), expected.end(), uploads.begin())) {
        return Fail(stage, "unexpected plane upload counts or byte sizes");
    }
    return CheckPixels(owner, *view, scene, stage);
}

int CheckPlanes(Device& owner, D3D_DRIVER_TYPE driver)
{
    Set_Native_Scene_Plane_Checks(CountUpload, AllowAllocation);
    Dx11SpriteRaster raster;
    Scene scene(19, 11, 0x4120);
    const auto full = scene.PlaneBytes();
    const auto native = [&](NativeSceneChanges changes, std::initializer_list<unsigned> expected, const char* stage) {
        return CheckRender(raster, owner, scene, scene.Native(changes), expected, stage);
    };
    if (native({1}, {full, full, full}, "first native upload") || CheckAllocations(3, "first native upload")) return 1;
    --scene.command.x;
    if (native({1}, {}, "same planes with a moved command") || CheckAllocations(0, "same revision")) return 1;
    ++scene.command.x;

    const ScenePlaneRect colorRect{15, 7, 18, 10};
    for (unsigned y = colorRect.top; y < colorRect.bottom; ++y) {
        for (unsigned x = colorRect.left; x < colorRect.right; ++x) {
            scene.color[y * scene.stride + x] = static_cast<unsigned short>(0xf001 + y * 19 + x);
        }
    }
    if (native({2, 1, colorRect}, {18}, "padded color crossing rows and raster bins")) return 1;
    constexpr unsigned sprite = 9 * 19 + 17;
    scene.depth[sprite - 19] = 99;
    scene.alpha[sprite] = 17;
    if (native({3, 2, {}, {17, 8, 18, 10}, {17, 9, 19, 11}}, {4, 8}, "independent depth and alpha boxes")
        || native({4, 3}, {}, "new revision with no plane edits")) return 1;

    uploadCount = 0;
    auto invalid = scene.Native({5, 4, {}, {17, 9, 20, 10}});
    if (raster.Render(*owner.device.Get(), *owner.context.Get(), invalid) || uploadCount) {
        return Fail("invalid region", "accepted or modified a plane");
    }
    scene.depth[sprite] = 90;
    if (native({5, 4, {}, {17, 9, 18, 10}}, {2}, "retry corrected depth region")) return 1;

    scene.color[0] = 0x0777;
    scene.depth[sprite] = 590;
    scene.alpha[sprite] = 0;
    scene.color[10 * scene.stride + 18] = 0x1111;
    const NativeSceneChanges skipped{7, 6, {18, 10, 19, 11}};
    if (native(skipped, {full, full, full}, "missed intermediate revision")) return 1;

    Scene packed(19, 11, 0x6250);
    std::vector<unsigned> packedColor(packed.depth.size());
    std::vector<unsigned> packedAlpha(packed.alpha.size());
    for (unsigned i = 0; i < packedColor.size(); ++i) packedColor[i] = packed.PackedBase(i);
    auto packedInput = packed.Input();
    packedInput.pixels = packedColor;
    packedInput.alpha = packedAlpha;
    if (CheckRender(raster, owner, packed, packedInput, {}, "switch to packed planes")
        || native(skipped, {full, full, full}, "switch back to native planes")) return 1;

    scene.color[0] = 0x1234;
    if (native({}, {full, full, full}, "untracked native input")) return 1;
    scene.color[0] = 0x5678;
    if (native({}, {full, full, full}, "untracked input in the same storage")
        || native({8, 7, {0, 0, 1, 1}}, {full, full, full}, "tracked input after an untracked upload")) return 1;

    Scene resized(11, 19, 0x3300); // Same pixel count, different row geometry.
    const auto resizedInput = resized.Native({9, 8});
    allocationLimit = 2;
    allocationCount = uploadCount = 0;
    if (raster.Render(*owner.device.Get(), *owner.context.Get(), resizedInput)
        || allocationCount != 3 || uploadCount) return Fail("failed resize", "expected failure allocating the third plane");
    allocationLimit = 3;
    if (CheckRender(raster, owner, resized, resizedInput, {full, full, full}, "retry partial allocation")
        || CheckAllocations(1, "retry partial allocation")) return 1;

    Device replacement;
    if (FAILED(replacement.Create(driver))) return Fail("rebuild", "create replacement device");
    if (CheckRender(raster, replacement, resized, resizedInput, {full, full, full}, "replacement device")
        || CheckAllocations(3, "replacement device")
        || CheckRender(raster, replacement, resized, resizedInput, {}, "reuse after device replacement")) return 1;
    std::puts("Native scene residency passed pixel, upload, switch, and recovery checks.");
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    const bool hardware = argc == 2 && std::strcmp(argv[1], "hardware") == 0;
    if (argc != 2 || (!hardware && std::strcmp(argv[1], "warp") != 0)) {
        return Fail("dx11_scene_planes_check", "expected warp or hardware");
    }
    Device owner;
    const auto driver = hardware ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP;
    const auto status = owner.Create(driver);
    if (FAILED(status)) {
        std::fprintf(stderr, "D3D11CreateDevice: 0x%08lX\n", static_cast<unsigned long>(status));
        return hardware ? 77 : 1;
    }
    return CheckPlanes(owner, driver);
}
