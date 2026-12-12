// SPDX-License-Identifier: GPL-3.0-or-later
// check_surface_write.ps1 -Fixture alpha_surface_check
#define INCLUDE_COM
#include "always.h"
#include "geometry.h"
#include "msanim.h"
#include "game/gpu_sprite_batch.cpp"

namespace {
using namespace YR::Display;
using Microsoft::WRL::ComPtr;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); return false; } } while (false)

// Use the actual full-redraw size as well as an odd pitch with a short last
// page. Only the fixture walks the entire reference plane or reads back D3D.
bool Check_Clear(ABuffer& ring, unsigned short* base, unsigned words, unsigned expected)
{
    SurfaceWork work;
    surfaceWork = &work;
    const bool ok = ring.Fill(127);
    surfaceWork = nullptr;
    if (work.fill.pixels != expected)
        std::fprintf(stderr, "Clear wrote %zu words, expected %u\n", work.fill.pixels, expected);
    CHECK(ok && work.fill.pixels == expected && !work.lock.calls);
    CHECK(std::all_of(base, base + words, [](auto v) { return v == 127; }));
    return true;
}

bool Check_Mask(ID3D11Device& device, ID3D11DeviceContext& context, PublishedShroud& mask,
    const Rect& view, const std::vector<unsigned short>& expected)
{
    auto* srv = mask.Resolve(device, context, view.Width, view.Height);
    CHECK(srv);
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Texture2D> texture, staging;
    srv->GetResource(&resource);
    CHECK(SUCCEEDED(resource.As(&texture)));
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    CHECK(desc.Format == DXGI_FORMAT_R32_UINT && desc.Width == view.Width && desc.Height == view.Height);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.BindFlags = desc.MiscFlags = 0;
    CHECK(SUCCEEDED(device.CreateTexture2D(&desc, nullptr, &staging)));
    context.CopyResource(staging.Get(), texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    CHECK(SUCCEEDED(context.Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
    bool ok = true;
    for (int y = 0; y < view.Height && ok; ++y) {
        const auto* row = static_cast<const unsigned char*>(mapped.pData) + y * mapped.RowPitch;
        const auto* ref = expected.data() + y * view.Width;
        ok = std::equal(ref, ref + view.Width, reinterpret_cast<const unsigned*>(row));
    }
    context.Unmap(staging.Get(), 0);
    CHECK(ok);
    std::vector<unsigned short> replay(expected.size());
    mask.Replay(replay, view.Width);
    CHECK(replay == expected);
    return true;
}

bool Run(ID3D11Device& device, ID3D11DeviceContext& context, int width, int height)
{
    constexpr unsigned page = DepthRingWrites::PageBytes / 2;
    const unsigned words = width * height, tail = (words - 1) % page + 1;
    const Rect view(0, 0, width, height);
    PublishedShroud mask;
    std::vector<unsigned short> expected(words, 127);
    {
        ABuffer ring(view);
        AlphaBuffer = &ring;
        auto* surface = ring.Get_Surface();
        auto* raw = static_cast<unsigned short*>(surface->Lock());
        CHECK(raw && surface->Unlock());
        CHECK(Check_Clear(ring, raw, words, 0));
        auto* last = reinterpret_cast<unsigned short*>(ring.Get_Buffer_Offset({width - 1, height - 1}));
        CHECK(last == raw + words - 1);
        raw[0] = 0xffff;
        *last = 0;
        CHECK(Check_Clear(ring, raw, words, page + tail));
        CHECK(Check_Clear(ring, raw, words, 0));
        CHECK(surface->Lock() == raw && surface->Lock() == raw);
        *last = 300;
        CHECK(Check_Clear(ring, raw, words, tail) && surface->Unlock() && surface->Unlock());
        CHECK(ring.Fill(31, {1, 0, 3, 1}) && raw[1] == 31 && raw[4] == 127);
        CHECK(Check_Clear(ring, raw, words, page));
        // Overflow the bounded page list. A truncated list may never stand
        // in for the full restore, even when the omitted word is at the end.
        for (unsigned i = 0; i < page * DepthRingWrites::Limit; i += page) raw[i] = 0;
        *last = 1;
        CHECK(Check_Clear(ring, raw, words, words));
        CHECK(ring.Fill(256) && raw[0] == 256 && *last == 256);
        CHECK(Check_Clear(ring, raw, words, words) && Check_Clear(ring, raw, words, 0));
        ring.Pan(-1, 0, 127);
        CHECK(ring.Fill(127));
        auto* origin = reinterpret_cast<unsigned short*>(ring.Get_Buffer_Offset({0, 0}));
        CHECK(origin == last);
        *origin = 9;
        CHECK(Check_Clear(ring, raw, words, tail));

        std::array<unsigned char, 3> stamp{45, 0xfe, 203};
        {
            auto capture = Capture_Shroud(&ring, view);
            CHECK(capture);
            Raster::Active_Shroud_Mask(ring)->Stamp({{0, 0, 3, 1}, {0, 0}, 3, stamp,
                Raster::ShroudAsset::Shroud, 0, Raster::ShroudOp::Replace});
        }
        expected[0] = 45;
        expected[2] = 203;
        CHECK(Shroud_Deferred() && *last == 127 && raw[1] == 127 && mask.Capture(view, view));
        CHECK(Check_Mask(device, context, mask, view, expected));
        Shroud_Read({0, 0, 3, 1});
        CHECK(*last == 45 && raw[0] == 127 && raw[1] == 203);
        CHECK(Check_Clear(ring, raw, words, page + tail) && !Shroud_Deferred());
        CHECK(ring.Fill(0));
    }
    AlphaBuffer = nullptr;
    mask.Release_Device();
    CHECK(Check_Mask(device, context, mask, view, expected));
    std::printf("%dx%d clean=0 sparse=%u dense=%u words, escaped writes, pan, GPU and replay match\n",
        width, height, page + tail, words);
    return true;
}

bool Check_Small()
{
    ABuffer ring({0, 0, 65, 39});
    auto* base = reinterpret_cast<unsigned short*>(ring.Get_Buffer_Offset({0, 0}));
    base[0] = 0;
    return Check_Clear(ring, base, 65 * 39, 65 * 39);
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2 || (std::strcmp(argv[1], "warp") && std::strcmp(argv[1], "hardware"))) return 2;
    SetEnvironmentVariableA("YR_X64_GPU_SPRITES", "1");
    SetEnvironmentVariableA("YR_X64_GPU_TERRAIN", "1");
    SetEnvironmentVariableA("YR_X64_GPU_SHROUD", "1");
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const bool warp = !std::strcmp(argv[1], "warp");
    if (FAILED(D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE,
        nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)) ||
        device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) return 1;
    batch.frameActive = true;
    const bool ok = Check_Small() && Run(*device.Get(), *context.Get(), 632, 568) &&
        Run(*device.Get(), *context.Get(), 633, 569);
    batch.frameActive = false;
    AlphaBuffer = nullptr;
    if (!ok) return 1;
    std::printf("PASS %s: alpha surface full-plane checks.\n", argv[1]);
    return 0;
}
