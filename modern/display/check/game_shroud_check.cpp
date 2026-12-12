// SPDX-License-Identifier: GPL-3.0-or-later
// Run check_battlefield_anim.ps1 -Fixture game_shroud_check with an x64 Release build.
#define INCLUDE_COM
#include "always.h"
#include "geometry.h"
#include "_rect.h"
#include "blit.h"
#include "bsurface.h"
#include "dsurface.h"
#include "msanim.h"
#include "rlerle.h"
#include "game/gpu_sprite_batch.cpp"

namespace {
using namespace YR::Display;
using Microsoft::WRL::ComPtr;

constexpr int Width = 81, Height = 27, Top = 3, MaskWidth = 67, MaskHeight = 19;
constexpr unsigned short Background = 0x39e7;
const Rect Scene(0, 0, Width, Height), View(0, Top, MaskWidth, MaskHeight);
using Pixels = std::array<unsigned, Width * Height>;
#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); return false; } } while (false)

struct Shape {
    SHPFile file{};
    std::array<unsigned char, MaskWidth * MaskHeight> pixels;

    explicit Shape(unsigned char value)
    {
        file.Count = 1;
        auto& frame = file.Frames[0];
        frame.Width = file.Width = MaskWidth;
        frame.Height = file.Height = MaskHeight;
        frame.Offset = static_cast<int>(reinterpret_cast<char*>(pixels.data()) - reinterpret_cast<char*>(&file));
        pixels.fill(value);
        pixels[1] = 0xfe;
        pixels[3] = 0;
        pixels[5] = 255;
    }
};

void Draw(ABuffer& alpha, Shape& cover, Shape& fog)
{
    Raster::DrawShroudFrame(alpha, cover.file, 0, View.Top_Left(), View, Top);
    Raster::DrawFogFrame(alpha, fog.file, 0, {-1, Top}, View, Top);
    Raster::ClearShroudRect(alpha, {31, 8, 5, 2});
    Raster::DrawFogFrame(alpha, fog.file, 0, {2, Top}, Rect(32, Top + 8, 6, 6), Top);
}

bool Queue_Plane()
{
    std::array<unsigned short, 256> shades{};
    static std::array<unsigned short, 65536> palette{};
    for (unsigned i = 0; i < shades.size(); ++i) {
        shades[i] = static_cast<unsigned short>(i << 8);
        palette[shades[i] | 7] = static_cast<unsigned short>(0xab00 | i);
    }
    std::array<unsigned char, MaskWidth * MaskHeight> indices;
    indices.fill(7);
    TerrainBatchScope terrain(CompositeSurface);
    TerrainCaptureGuard capture(*CompositeSurface, true);
    auto* pixels = static_cast<unsigned short*>(CompositeSurface->Lock(View.Top_Left()));
    CHECK(pixels && capture);
    const TerrainDraw draw{CompositeSurface, pixels, CompositeSurface->Stride(), indices.data(), nullptr,
        nullptr, 0, reinterpret_cast<unsigned short*>(Shroud_Offset(*AlphaBuffer,
            {0, 0}, MaskWidth, MaskHeight, true)), MaskWidth, 0, shades.data(), palette.data(), 65536};
    CHECK(Try_Queue_Terrain_Extra(draw, View, MaskWidth));
    CompositeSurface->Unlock();
    return true;
}

bool Check_Unlit_Copies()
{
    // A HUD window can extend beyond the tactical ring. These SHP formats never consume alpha.
    std::array<unsigned short, 256> palette{};
    palette[2] = 0x5151;
    std::array<unsigned char, 2> raw{2, 2};
    alignas(unsigned short) std::array<unsigned char, 4> rle{4, 0, 2, 2};
    BSurface indexed(2, 1, 1, raw.data()), encoded(2, 1, 1, rle.data());
    BSurface target(Width, Height, 2);
    const Rect rect(MaskWidth + 1, 0, 2, 1);
    CHECK(Bit_Blit(target, rect, indexed, indexed.Get_Rect(), BlitTransXlat<unsigned short>(palette.data())));
    CHECK(Shroud_Deferred());
    CHECK(Bit_Blit(target, rect, indexed, indexed.Get_Rect(), BlitPlainXlat<unsigned short>(palette.data())));
    CHECK(Shroud_Deferred());
    palette[2] = 0x1234;
    CHECK(RLE_Blit(target, rect, encoded, encoded.Get_Rect(), RLEBlitTransXlat<unsigned short>(palette.data())));
    CHECK(Shroud_Deferred());
    auto* row = static_cast<unsigned short*>(target.Lock(rect.Top_Left()));
    CHECK(row[0] == palette[2] && row[1] == palette[2]);
    target.Unlock();
    return true;
}

bool Compare_GPU(Dx11SpriteRaster& raster, ID3D11Device& device, ID3D11DeviceContext& context,
    const Pixels& expected, unsigned revision)
{
    SpriteLockScope lock(VisibleSurface);
    const auto* pixels = VisibleSurface->Lock();
    CHECK(pixels);
    auto* mask = published.shroud.Source();
    // Deliberately empty alpha damage on a switch back to CPU. The texture must still be restored.
    const NativeSceneChanges changes{revision, revision - 1, {}, {}, {}};
    const SpriteRasterInput input{Width, Height, {}, {}, published.commands, published.rows,
        published.bytes, published.tables, {}, {pixels, static_cast<std::size_t>(VisibleSurface->Stride()),
        published.depth, mask ? std::span<const unsigned short>{} : published.alpha, changes, mask}};
    auto* scene = raster.Render(device, context, input);
    VisibleSurface->Unlock();
    CHECK(scene);
    // Only the off-screen regression reads GPU output. Check all RGB565 and depth words.
    ComPtr<ID3D11Resource> resource;
    scene->GetResource(&resource);
    ComPtr<ID3D11Buffer> buffer, staging;
    CHECK(SUCCEEDED(resource.As(&buffer)));
    D3D11_BUFFER_DESC desc{};
    buffer->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.BindFlags = desc.MiscFlags = desc.StructureByteStride = 0;
    CHECK(SUCCEEDED(device.CreateBuffer(&desc, nullptr, &staging)));
    context.CopyResource(staging.Get(), buffer.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    CHECK(SUCCEEDED(context.Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
    const bool ok = !std::memcmp(expected.data(), mapped.pData, sizeof(expected));
    context.Unmap(staging.Get(), 0);
    CHECK(ok);
    return true;
}

bool Check(ID3D11Device& device, ID3D11DeviceContext& context)
{
    Dx11SpriteRaster raster;
    Shape cover(90), fog(108);
    ABuffer reference(View);
    auto& alpha = *AlphaBuffer;
    alpha.Pan(-6, 0, 127);
    CHECK(alpha.Fill(127));
    CHECK(!Capture_Shroud(&alpha, View, true)); // No live hardware frame.
    batch.frameActive = true;
    CHECK(!Capture_Shroud(&alpha, View, false)); // Partial redraw or alpha shapes.
    CHECK(!Capture_Shroud(&alpha, Rect(1, Top, MaskWidth, MaskHeight), true));
    CHECK(alpha.Fill(23) && !Capture_Shroud(&alpha, View, true));

    for (unsigned revision = 1; revision <= 4; ++revision) {
        const bool gpu = revision == 2 || revision == 3;
        Clear_Batch();
        cover.pixels[0] = static_cast<unsigned char>(90 + revision);
        cover.pixels[MaskWidth - 1] = static_cast<unsigned char>(86 + revision);
        reference.Fill(127);
        Draw(reference, cover, fog);
        Pixels expected;
        expected.fill(0xffff0000u | Background);
        for (int y = 0; y < MaskHeight; ++y) {
            for (int x = 0; x < MaskWidth; ++x) {
                const auto shade = *reinterpret_cast<unsigned short*>(reference.Get_Buffer_Offset({x, y}));
                expected[(y + Top) * Width + x] = 0xffffab00u | shade;
            }
        }
        batch.frameActive = false;
        CHECK(CompositeSurface->Fill_Rect(Scene, Background));
        CHECK(VisibleSurface->Fill_Rect(Scene, Background));
        batch.frameActive = true;
        CHECK(DepthBuffer->Fill(0xffff) && alpha.Fill(127));
        {
            auto capture = Capture_Shroud(&alpha, View, gpu);
            CHECK(bool(capture) == gpu);
            Draw(alpha, cover, fog);
        }
        cover.pixels[0] = cover.pixels[MaskWidth - 1] = 0; // SHP source is no longer valid.
        auto* first = reinterpret_cast<unsigned short*>(Shroud_Offset(alpha, {0, 0}, 1, 1, true));
        auto* last = reinterpret_cast<unsigned short*>(Shroud_Offset(alpha, {MaskWidth - 1, 0}, 1, 1, true));
        if (gpu) {
            CHECK(*first == 127 && *last == 127);
            CHECK(Check_Unlit_Copies());
            Shroud_Read({0, Top, 1, 1});
            CHECK(*first == (expected[Top * Width] & 255) && *last == 127);
            CHECK(*reinterpret_cast<unsigned short*>(Shroud_Offset(alpha, {0, 0}, 1, 1, false)) == *first);
            CHECK(*first == (expected[Top * Width] & 255));
        }
        CHECK(Queue_Plane());
        CHECK(Shroud_Deferred() == gpu);
        {
            SpriteCopyScope copy(VisibleSurface, Scene, CompositeSurface, Scene);
            CHECK(Shroud_Deferred() == gpu);
            CHECK(VisibleSurface->Blit_From(Scene, *CompositeSurface, Scene));
            CHECK(Shroud_Deferred() == gpu);
            copy.Commit();
        }
        if (published.commands.size() != 1 || bool(published.shroud.Source()) != gpu) {
            std::fprintf(stderr, "revision=%u draws=%zu active=%d published=%d\n",
                revision, published.commands.size(), Shroud_Deferred(), !!published.shroud.Source());
            return false;
        }
        if (gpu) CHECK(*last == 127 && Shroud_Deferred());
        CHECK(Compare_GPU(raster, device, context, expected, revision));
        if (gpu) {
            CHECK(*last == 127);
            if (revision == 2) {
                // The same immutable scene must recreate its mask after a device change.
                ComPtr<ID3D11Device> replacement;
                ComPtr<ID3D11DeviceContext> replacementContext;
                CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr,
                    0, D3D11_SDK_VERSION, &replacement, nullptr, &replacementContext)));
                CHECK(Compare_GPU(raster, *replacement.Get(), *replacementContext.Get(), expected, revision));
            }
            CHECK(Compare_GPU(raster, device, context, expected, revision));
            CHECK(*reinterpret_cast<unsigned short*>(alpha.Get_Buffer_Offset({MaskWidth - 1, 0})) ==
                (expected[Top * Width + MaskWidth - 1] & 255));
            CHECK(!Shroud_Deferred());
        }
        // Replace the live ring before simulating a failed GPU presentation.
        Clear_Batch();
        CHECK(alpha.Fill(42));
        std::array<unsigned short, Width * Height> replay;
        replay.fill(Background);
        if (revision == 3) {
            Dx11Presenter unavailable;
            Rgb565FrameView frame{replay.data(), Width, Height, Width * sizeof(unsigned short)};
            long result = S_OK;
            CHECK(!Try_Present_Sprites(unavailable, frame, true, result));
            CHECK(FAILED(result) && frame.pixels == published.fallback.data() && published.commands.empty());
            std::memcpy(replay.data(), frame.pixels, sizeof(replay));
        } else {
            Replay_Published(replay.data(), Width);
        }
        for (std::size_t i = 0; i < expected.size(); ++i) CHECK(replay[i] == (expected[i] & 0xffff));
    }
    // An unsupported atlas collision aborts capture in order, including subsequent fog stamps.
    Shape alternate(20);
    CHECK(alpha.Fill(127));
    {
        auto target = Capture_Shroud(&alpha, View, true);
        CHECK(target);
        Raster::DrawShroudFrame(alpha, cover.file, 0, View.Top_Left(), View, Top);
        Draw(alpha, alternate, fog);
    }
    CHECK(!Shroud_Deferred());
    CHECK(*reinterpret_cast<unsigned short*>(alpha.Get_Buffer_Offset({8, 1})) == 1);
    CHECK(alpha.Fill(127));
    {
        auto target = Capture_Shroud(&alpha, View, true);
        CHECK(target);
        Draw(alpha, alternate, fog);
    }
    CHECK(Shroud_Deferred());
    alpha.Pan(1, 0, 127);
    CHECK(!Shroud_Deferred());
    CHECK(*reinterpret_cast<unsigned short*>(alpha.Get_Buffer_Offset({7, 1})) == 1);
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2 || (std::strcmp(argv[1], "warp") && std::strcmp(argv[1], "hardware"))) return 2;
    const bool warp = !std::strcmp(argv[1], "warp");
    SetEnvironmentVariableA("YR_X64_GPU_SPRITES", "1");
    SetEnvironmentVariableA("YR_X64_GPU_TERRAIN", "1");
    SetEnvironmentVariableA("YR_X64_GPU_SHROUD", "1");
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    if (FAILED(D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, nullptr,
            0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context))
        || device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) return warp ? 1 : 77;
    std::unique_ptr<DSurface> composite(DSurface::Create_Memory_Surface(Width, Height));
    std::unique_ptr<DSurface> visible(DSurface::Create_Memory_Surface(Width, Height));
    if (!composite || !visible) return 1;
    CompositeSurface = composite.get();
    VisibleSurface = visible.get();
    ZBuffer depth(View);
    ABuffer alpha(View);
    DepthBuffer = &depth;
    AlphaBuffer = &alpha;
    const bool ok = Check(*device.Get(), *context.Get());
    batch.frameActive = false;
    Clear_Batch();
    published.commands.clear();
    published.shroud.Reset();
    Shroud_Reset(alpha, false);
    VisibleSurface = CompositeSurface = nullptr;
    DepthBuffer = nullptr;
    AlphaBuffer = nullptr;
    if (!ok) return 1;
    std::printf("PASS: logical GPU shroud, CPU dirty reads, replay, pan and native transitions on %s.\n", argv[1]);
    return 0;
}
