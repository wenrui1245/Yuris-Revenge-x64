// SPDX-License-Identifier: GPL-3.0-or-later
// Run with check_surface_write.ps1. Only this off-screen fixture reads back D3D11.
#define INCLUDE_COM
#include "always.h"
#include "dialog.h"
#include "geometry.h"
#include "msanim.h"
#include "scheme.h"
#include "game/gpu_sprite_batch.cpp"

namespace {
using namespace YR::Display;
using Microsoft::WRL::ComPtr;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); return false; } } while (false)

constexpr int Width = 65, Height = 39;
const Rect Area(0, 0, Width, Height);
constexpr unsigned short Base = 0x3165, Depth = 0x4321;
using Colors = std::array<unsigned short, Width * Height>;

bool Check_GPU(Dx11SpriteRaster& raster, ID3D11Device& device, ID3D11DeviceContext& context, const Colors& expected)
{
    ComPtr<ID3D11Resource> resource;
    {
        SpriteLockScope inspect(VisibleSurface);
        const auto* pixels = VisibleSurface->Lock();
        CHECK(pixels);
        const SpriteRasterInput input{Width, Height, {}, {}, published.commands, published.rows,
            published.bytes, published.tables, {}, {pixels, static_cast<std::size_t>(VisibleSurface->Stride()),
            published.depth, published.alpha}};
        auto* view = raster.Render(device, context, input);
        CHECK(VisibleSurface->Unlock() && view);
        view->GetResource(&resource);
    }
    ComPtr<ID3D11Buffer> result, staging;
    CHECK(SUCCEEDED(resource.As(&result)));
    D3D11_BUFFER_DESC desc{};
    result->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.BindFlags = desc.MiscFlags = desc.StructureByteStride = 0;
    CHECK(SUCCEEDED(device.CreateBuffer(&desc, nullptr, &staging)));
    context.CopyResource(staging.Get(), result.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    CHECK(SUCCEEDED(context.Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
    const auto* actual = static_cast<const unsigned*>(mapped.pData);
    bool ok = true;
    for (unsigned i = 0; i < expected.size(); ++i) {
        const unsigned packed = (unsigned(Depth) << 16) | expected[i];
        if (actual[i] == packed) continue;
        std::fprintf(stderr, "RGB565/Z (%u,%u) got %08x expected %08x\n", i % Width, i / Width, actual[i], packed);
        ok = false;
        break;
    }
    context.Unmap(staging.Get(), 0);
    return ok;
}

bool Check_Colors(Surface& surface, const Colors& expected)
{
    const auto* pixels = surface.Lock();
    CHECK(pixels);
    const bool ok = !std::memcmp(pixels, expected.data(), sizeof(expected));
    return surface.Unlock() && ok;
}

bool Check_Frame(ID3D11Device& device, ID3D11DeviceContext& context, DSurface& target, DSurface& visible,
    const Colors& expected, unsigned count)
{
    CHECK(batch.pending.size() == count);
    {
        SpriteCopyScope copy(&visible, Area, &target, Area);
        CHECK(copy.Copy_Visible_Base());
        copy.Commit();
    }
    Dx11SpriteRaster raster, restored;
    CHECK(published.commands.size() == count && Check_GPU(raster, device, context, expected));
    Release_Sprite_Device();
    CHECK(Check_GPU(restored, device, context, expected));
    if (published.commands.front().paletteOffset) {
        // Reject an invalid phase, a wrapped uint numerator and an oversized
        // horizontal read before dispatching any commands.
        SpriteLockScope inspect(&visible);
        const auto* pixels = visible.Lock();
        CHECK(pixels);
        const auto original = published.commands.front();
        auto image = original;
        const SpriteRasterInput invalid{Width, Height, {}, {}, {&image, 1}, published.rows,
            published.bytes, published.tables, {}, {pixels, std::size_t(visible.Stride()), published.depth, published.alpha}};
        image.baseZ = image.paletteOffset;
        CHECK(!restored.Render(device, context, invalid));
        image = original;
        image.shadeOffset = UINT_MAX;
        CHECK(!restored.Render(device, context, invalid));
        image = original;
        image.shadeOffset *= 2;
        CHECK(!restored.Render(device, context, invalid));

        Dx11Presenter unavailable;
        long result = S_OK;
        Rgb565FrameView frame{pixels, Width, Height, std::size_t(visible.Stride())};
        CHECK(!Try_Present_Sprites(unavailable, frame, true, result) && FAILED(result) &&
            published.commands.empty() && frame.pixels == pixels &&
            !std::memcmp(pixels, expected.data(), sizeof(expected)) && visible.Unlock());
    }
    CHECK(Check_Colors(visible, expected) && published.commands.empty());
    CHECK(Check_Colors(target, expected) && batch.pending.empty());
    return true;
}

struct Measure {
    SurfaceWork work;
    Measure() { surfaceWork = &work; }
    ~Measure() { surfaceWork = nullptr; }
};

// A foreground point in the next pan's uncovered strip survives retirement
// of the foreground command list. The reverse pan replaces it with the tile.
bool Point_Across_Pan()
{
    const Rect view(0, 0, 632, 568);
    const Point2D point(22, 335);
    DSurface tile(800, 600), target(800, 600);
    ZBuffer depth(view);
    ABuffer alpha(view);
    TileSurface = &tile;
    CompositeSurface = &target;
    DepthBuffer = &depth;
    AlphaBuffer = &alpha;
    CHECK(tile.Fill(Base) && target.Fill(0));
    batch.frameActive = true;
    CHECK(Begin_Terrain_Frame(view, true) && depth.Fill(0xffff) && alpha.Fill(127));
    const auto restore = [&] {
        SpriteCopyScope copy(CompositeSurface, view, TileSurface, view);
        CHECK(copy.Copy_Terrain_Base() || CompositeSurface->Blit_From(view, *TileSurface, view));
        copy.Commit();
        return true;
    };
    CHECK(restore() && batch.base.Tracks(&target));
    {
        SpriteLockScope pass(&target);
        CHECK(target.Lock());
    }
    {
        PrimitiveBatchScope foreground(&target);
        CHECK(target.Put_Pixel(point, 0xe00f));
    }
    CHECK(target.Unlock()); // No read or publication may materialize a pending point before the pan.
    const auto pan = [&](int dx) {
        CHECK(!Begin_Terrain_Frame(view, false));
        Set_Scene_Pan(dx, 0);
        const Point2D shift(dx, 0);
        const auto src = Intersect(view, view - shift);
        CHECK(Pan_Terrain_Frame(src + shift, src));
        depth.Pan(-dx, 0, 0xffff);
        alpha.Pan(-dx, 0, 127);
        auto* old = CompositeSurface;
        CompositeSurface = static_cast<DSurface*>(TileSurface);
        TileSurface = old;
        return restore();
    };
    CHECK(pan(23) && CompositeSurface->Get_Pixel(point) == 0xe00f &&
        CompositeSurface->Get_Pixel({45, 335}) == Base);
    CHECK(pan(-23) && CompositeSurface->Get_Pixel(point) == Base);
    Clear_Batch();
    batch.frameActive = false;
    TileSurface = CompositeSurface = nullptr;
    DepthBuffer = nullptr;
    AlphaBuffer = nullptr;
    std::puts("Foreground (22,335) remains in the uncovered strip and is replaced on reverse pan");
    return true;
}

bool Points(ID3D11Device& device, ID3D11DeviceContext& context)
{
    DSurface target(Width, Height), visible(Width, Height), reference(Width, Height);
    CompositeSurface = &target;
    VisibleSurface = &visible;
    Clear_Batch();
    batch.frameActive = false;
    CHECK(target.Fill(Base) && reference.Fill(Base));
    DSurface::RedRight = 11;
    DSurface::GreenRight = 5;
    DSurface::BlueRight = 0;
    DSurface::RedLeft = DSurface::BlueLeft = 3;
    DSurface::GreenLeft = 2;
    PaletteClass palette(RGBClass(0, 0, 0));
    HSVClass hue(75, 220, 255);
    ColorScheme scheme("Surface", hue, palette, palette, 1, true);
    const auto paint = [&](DSurface& dest) {
        LogicalSurface = &dest;
        // The two corners overwrite ends of previously submitted lines.
        Draw_Box({3, 4, 27, 13}, BOXSTYLE_RAISED, true);
        LogicalSurface = nullptr;
        return dest.Put_Pixel({0, 0}, 0x12345) && dest.Put_Pixel_Clip({64, 38}, -1, Area) &&
            !dest.Put_Pixel_Clip({1, 1}, 1, {2, 0, 3, 3}) && !dest.Put_Pixel({Width, 0}, 1);
    };
    Colors expected;
    CHECK(paint(reference));
    const auto* result = reference.Lock();
    CHECK(result);
    std::memcpy(expected.data(), result, sizeof(expected));
    CHECK(reference.Unlock() && expected.front() == 0x2345 && expected.back() == 0xffff &&
        expected[17 * Width + 3] != Base && expected[17 * Width + 3] == expected[4 * Width + 30]);
    Measure m;
    batch.frameActive = true;
    {
        SpriteLockScope pass(&target);
        CHECK(target.Lock());
    }
    {
        PrimitiveBatchScope primitives(&target);
        CHECK(paint(target));
    }
    CHECK(target.Unlock() && !m.work.fill.calls && !m.work.lock.calls);
    CHECK(batch.pending.size() == 9 && batch.rows.size() == 9 && batch.bytes.empty());
    {
        SpriteLockScope inspect(&target);
        CHECK(target.Get_Pixel({3, 17}) == Base && target.Get_Pixel({0, 0}) == Base);
    }
    CHECK(Check_Frame(device, context, target, visible, expected, 9));
    auto* raw = static_cast<unsigned short*>(target.Lock());
    CHECK(raw && target.Put_Pixel({0, 0}, 42) && raw[0] == 42 && target.Unlock());
    CHECK(target.Put_Pixel({0, 0}, 43) && raw[0] == 43 && batch.pending.empty());
    raw[0] = 44;
    CHECK(target.Get_Pixel({0, 0}) == 44);
    batch.frameActive = false;
    std::puts("Draw_Box and clipped points: 9 GPU solids, no CPU corner replay, held and escaped aliases immediate");
    return true;
}

bool Copies(ID3D11Device& device, ID3D11DeviceContext& context)
{
    DSurface target(Width, Height), visible(Width, Height);
    CompositeSurface = &target;
    VisibleSurface = &visible;
    batch.frameActive = false;
    CHECK(target.Fill(Base));
    Clear_Batch();
    Colors expected;
    expected.fill(Base);
    const Rect srcClip(1, 1, 14, 11), dstClip(3, 2, 32, 17);
    const auto paint = [&](DSurface& out, Surface& src) {
        return out.Fill_Rect({5, 4, 15, 11}, 0xcafe) &&
            out.Blit_From(dstClip, {-2, 1, 15, 9}, src, srcClip, {-1, 0, 15, 9}) &&
            out.Blit_From({9, 5, 13, 9}, src, {2, 1, 13, 9}, true) &&
            out.Blit_From({7, 7, 15, 9}, out, {4, 5, 15, 9}, true);
    };
    Measure m;
    {
        DSurface src(17, 13), reference(Width, Height);
        auto* raw = static_cast<unsigned short*>(src.Lock());
        CHECK(raw && src.Unlock());
        for (int i = 0; i < 17 * 13; ++i) raw[i] = i % 5 ? 0x8200 + i : 0;
        CHECK(reference.Fill(Base) && paint(reference, src));
        CHECK(reference.Blit_From({39, 23, 13, 9}, src, {2, 1, 13, 9}));
        CHECK(reference.Blit_From({42, 24, 13, 9}, src, {2, 1, 13, 9}, true));
        const auto* result = reference.Lock();
        CHECK(result);
        std::memcpy(expected.data(), result, sizeof(expected));
        CHECK(reference.Unlock());
        m.work = {};
        batch.frameActive = true;
        CHECK(paint(target, src));
        // Reading the source of the overlapping copy consumed just its predecessors.
        CHECK(batch.pending.size() == 1 && batch.pending.front().command.mode == SceneRasterMode::HudImage);
        CHECK(target.Blit_From({39, 23, 13, 9}, src, {2, 1, 13, 9}));
        CHECK(target.Blit_From({42, 24, 13, 9}, src, {2, 1, 13, 9}, true));
        const auto words = batch.bytes.size();
        CHECK(target.Blit_From(Area, target, Area) && batch.bytes.size() == words && batch.pending.size() == 3);
        CHECK(!target.Blit_From({Width, 0, 2, 3}, src, {0, 0, 2, 3}));
        raw[19] ^= 0xffff; // Neither a later write nor source destruction may affect the packet.
        SpriteLockScope inspect(&target);
        CHECK(target.Get_Pixel({39, 23}) == Base);
    }
    CHECK(!m.work.blit.calls && !m.work.lock.calls && !m.work.fill.calls);
    CHECK(Check_Frame(device, context, target, visible, expected, 3));

    // The read above lent the caller a writable pointer. It remains live across Unlock.
    auto* escaped = static_cast<unsigned short*>(target.Lock());
    CHECK(escaped && target.Unlock());
    BSurface image(5, 3, 2);
    CHECK(image.Fill(0x1357));
    CHECK(target.Blit_From({0, 0, 5, 3}, image, image.Get_Rect()) && escaped[0] == 0x1357);
    escaped[0] = 0x2468;
    CHECK(target.Get_Pixel({0, 0}) == 0x2468 && batch.pending.empty() && m.work.blit.calls == 1);
    std::puts("5 RGB565 copies, 0 software blits before alias, 3 published images, 1 immediate alias blit");
    batch.frameActive = false;
    return true;
}

bool Scaling(ID3D11Device& device, ID3D11DeviceContext& context)
{
    DSurface target(Width, Height), visible(Width, Height), reference(Width, Height);
    CompositeSurface = &target;
    VisibleSurface = &visible;
    Clear_Batch();
    batch.frameActive = false;
    std::array<unsigned char, 1 + 17 * 13 * 2> storage{};
    BSurface image(17, 13, 2, storage.data() + 1);
    for (int i = 0; i < 17 * 13; ++i) {
        const unsigned short value = i % 3 ? 0x8800 + i : 0;
        std::memcpy(storage.data() + 1 + i * 2, &value, 2);
    }
    CHECK(target.Fill(Base) && reference.Fill(Base));
    const auto paint = [&](DSurface& out, bool capture) {
        CHECK(out.Blit_From({41, 2, 13, 17}, image, {1, 2, 13, 3}));
        if (capture) CHECK(batch.rows.size() == 17 && batch.bytes.size() == 3 * 7 &&
            batch.rows[0].rleOffset == batch.rows[5].rleOffset);
        CHECK(out.Blit_From({3, 2, 29, 17}, {-4, -2, 37, 20}, image,
            {2, 1, 13, 11}, {-2, -1, 15, 14}, true));
        if (capture) {
            const auto& cmd = batch.pending.back().command;
            CHECK(cmd.shadeOffset == 15 && cmd.paletteOffset == 37 && cmd.baseZ == 1);
            CHECK(batch.rows[cmd.firstRow].rleSize == 22 && cmd.width == 28);
        }
        CHECK(out.Blit_From({4, 21, 11, 7}, {-2, -1, 13, 8}, image,
            {0, 0, 17, 13}, {0, 0, 17, 13}));
        CHECK(out.Blit_From({43, 4, 18, 15}, out, {41, 2, 13, 17}, true));
        const auto words = batch.bytes.size();
        CHECK(out.Blit_From({12, 32, 15, 6}, image, {0, 0, 1, 1}, true));
        CHECK(out.Blit_From({29, 33, 19, 5}, image, {1, 0, 1, 1}));
        if (capture) CHECK(batch.pending.size() == 4 && batch.bytes.size() == words &&
            batch.pending.back().command.mode == SceneRasterMode::Solid);
        return true;
    };
    CHECK(paint(reference, false));
    Colors expected;
    const auto* pixels = reference.Lock();
    CHECK(pixels);
    std::memcpy(expected.data(), pixels, sizeof(expected));
    CHECK(reference.Unlock());
    Measure m;
    batch.frameActive = true;
    CHECK(paint(target, true));
    CHECK(!m.work.scale.calls && !m.work.lock.calls);
    storage.fill(0);
    CHECK(Check_Frame(device, context, target, visible, expected, 4));
    auto* raw = static_cast<unsigned short*>(target.Lock());
    CHECK(raw && target.Blit_From({1, 1, 7, 5}, image, {0, 0, 17, 13}) &&
        raw[Width + 1] == 0 && target.Unlock());
    CHECK(target.Blit_From({1, 1, 7, 5}, image, {0, 0, 17, 13}));
    raw[Width + 1] = 0x1122;
    CHECK(target.Get_Pixel({1, 1}) == 0x1122 && m.work.scale.calls == 2 && batch.pending.empty());
    std::puts("6 stretches, 0 software scales before alias, 17 output rows from 3 packed rows, 2 alias fallbacks");
    batch.frameActive = false;
    return true;
}

bool Check_Phases(ID3D11Device& device, ID3D11DeviceContext& context)
{
    DSurface target(Width, Height), reference(Width, Height), source(19, 15), visible(Width, Height);
    CompositeSurface = &target;
    VisibleSurface = &visible;
    Dx11SpriteRaster raster;
    auto* raw = static_cast<unsigned short*>(source.Lock());
    CHECK(raw && source.Unlock());
    for (int i = 0; i < 19 * 15; ++i) raw[i] = i % 4 ? i : 0;
    const Rect clip(4, 2, 31, 25), src(2, 1, 15, 13);
    unsigned hits = 0;
    for (int i = 0; i < 384; ++i) {
        const Rect dst(-i % 7, -(i / 7) % 5, 2 + i % 41, 2 + i % 29);
        const Rect part(i % 5 - 2, i % 3 - 1, 1 + i % 19, 1 + i % 15);
        Clear_Batch();
        batch.frameActive = false;
        CHECK(target.Fill(Base) && reference.Fill(Base));
        const bool expected = reference.Blit_From(clip, dst, source, src, part, i & 1);
        Measure m;
        batch.frameActive = true;
        CHECK(target.Blit_From(clip, dst, source, src, part, i & 1) == expected);
        CHECK(!m.work.scale.calls && !m.work.blit.calls);
        Colors colors;
        const auto* b = reference.Lock();
        CHECK(b);
        std::memcpy(colors.data(), b, sizeof(colors));
        CHECK(reference.Unlock());
        if (!batch.pending.empty()) {
            ++hits;
            {
                SpriteCopyScope copy(&visible, Area, &target, Area);
                CHECK(copy.Copy_Visible_Base());
                copy.Commit();
            }
            CHECK(published.commands.size() == 1 && Check_GPU(raster, device, context, colors));
        }
        Flush_Sprite_Batch();
        const SpriteLockScope inspect(&target);
        CHECK(Check_Colors(target, colors));
    }
    std::printf("384 clipped sampling phases, %u GPU readbacks and 384 replays match software\n", hits);
    return hits == 315;
}

bool Run(ID3D11Device& device, ID3D11DeviceContext& context)
{
    ZBuffer depth(Area);
    ABuffer alpha(Area);
    CHECK(depth.Fill(Depth));
    DepthBuffer = &depth;
    AlphaBuffer = &alpha;
    const bool ok = Points(device, context) && Copies(device, context) &&
        Scaling(device, context) && Check_Phases(device, context);
    batch.frameActive = false;
    Clear_Batch();
    VisibleSurface = CompositeSurface = nullptr;
    DepthBuffer = nullptr;
    AlphaBuffer = nullptr;
    return ok;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2 || (std::strcmp(argv[1], "warp") && std::strcmp(argv[1], "hardware"))) return 2;
    SetEnvironmentVariableA("YR_X64_GPU_SPRITES", "1");
    SetEnvironmentVariableA("YR_X64_GPU_TERRAIN", "1");
    const bool warp = !std::strcmp(argv[1], "warp");
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    if (FAILED(D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE,
        nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)) ||
        device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) return 1;
    if (!Point_Across_Pan() || !Run(*device.Get(), *context.Get())) return 1;
    std::printf("PASS %s: RGB565/Z 65x39, opaque/keyed snapshots, clipped self-copy, replay and escaped writes.\n", argv[1]);
    return 0;
}
