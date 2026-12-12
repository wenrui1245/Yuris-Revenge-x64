// SPDX-License-Identifier: GPL-3.0-or-later
// Run check_battlefield_anim.ps1 -Fixture glyph_mask_check with an x64 Release build.
#define INCLUDE_COM
#include "always.h"
#include "geometry.h"
#include "bitfont.h"
#include "game/gpu_sprite_batch.cpp"

namespace {
using namespace YR::Display;
using Microsoft::WRL::ComPtr;

constexpr int Width = 32, Height = 24;
constexpr unsigned short Background = 0x39e7, Ink = 0xf81f, Z = 0x1234;
const Rect Area(0, 0, Width, Height);
using Pixels = std::array<unsigned short, Width * Height>;

// Only 'X' and space exist. The third byte per row is padding, not part of the image.
struct Font : BitFont {
    unsigned short symbols[128]{};
    unsigned char masks[2][13]{
        {12, 0x81, 0x90, 0xee, 0x24, 0x60, 0xee, 0, 0, 0xee, 0xf1, 0xb0, 0xee},
        {6}
    };
    InternalData data{12, 3, 4, 5, 2, 13, symbols, reinterpret_cast<char*>(masks), 2};

    Font() : BitFont("fixture-no-font.fnt")
    {
        symbols['X'] = 1;
        symbols[' '] = 2;
        InternalPTR = &data;
        field_18 = data.Stride;
        field_1C = data.Lines;
        Make_Missing_Char();
        SetColor(Ink);
        SetShadowColor(0x001f);
    }
    ~Font() override { InternalPTR = nullptr; }
};

bool Check(bool ok, const char* message)
{
    if (!ok) std::fprintf(stderr, "%s\n", message);
    return ok;
}

bool Draw(Font& font, BitText& text, Surface* dest)
{
    font.Bounds = {10, 1, 29, 21};
    font.Lock(dest);
    font.Set_Tab_Origin(4);
    font.Set_Tab_Width(8);
    const bool advance = font.Blit('X', 1, 0, -1) == 14        // skip nine bits and one row
        && font.Blit('X', 2, 5, 0x07e0) == 15                  // skip exactly one byte
        && font.Blit('X', 7, 10, 0) == 20                      // black ink, span two bytes
        && font.Blit('X', 27, 20, -1) == 40                    // bottom/right clipping
        && font.Blit('X', 31, 2, -1) == 44                     // fully outside
        && font.Blit('\t', 7, 7, -1) == 12;
    font.UnLock(dest);
    if (!Check(advance, "clipping or tab changed the next character position")) return false;
    font.Bounds = {};
    const bool styles = text.Print(&font, dest, L"X ?", 0, 15, 0, 0) == 33
        && text.PrintBold(&font, dest, L"X", 15, 1, 0) == 30
        && text.DrawShadow(&font, dest, L"X", 14, 6, 0, 0, 0, 0, 0);
    font.SetClipMode(false);
    const int next = text.PrintChar(&font, dest, 'X', 0, 20);
    font.SetClipMode(true);
    return Check(styles && next == 13 && font.Color == Ink && font.State_2C == 1,
        "style pass changed spacing or font state");
}

bool Read(Surface& surface, Pixels& out)
{
    const auto* pixels = static_cast<const unsigned short*>(surface.Lock());
    if (!pixels) return false;
    for (int y = 0; y < Height; ++y) {
        std::memcpy(out.data() + Width * y, pixels + y * (surface.Stride() / 2), Width * 2);
    }
    surface.Unlock();
    return true;
}

bool Render(ID3D11Device& device, ID3D11DeviceContext& context, Surface& visible, const Pixels& expected)
{
    SpriteLockScope lock(&visible);
    const auto* pixels = visible.Lock();
    if (!pixels) return false;
    Dx11SpriteRaster raster;
    const SpriteRasterInput input{Width, Height, {}, {}, published.commands,
        published.rows, published.bytes, published.tables, {},
        {pixels, static_cast<std::size_t>(visible.Stride()), published.depth, published.alpha}};
    auto* scene = raster.Render(device, context, input);
    visible.Unlock();
    if (!scene) return false;

    // Readback is confined to this off-screen comparison.
    ComPtr<ID3D11Resource> result;
    scene->GetResource(result.GetAddressOf());
    ComPtr<ID3D11Buffer> buffer, staging;
    if (FAILED(result.As(&buffer))) return false;
    D3D11_BUFFER_DESC desc{};
    buffer->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.BindFlags = desc.MiscFlags = desc.StructureByteStride = 0;
    if (FAILED(device.CreateBuffer(&desc, nullptr, staging.GetAddressOf()))) return false;
    context.CopyResource(staging.Get(), buffer.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context.Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
    bool ok = true;
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const auto value = static_cast<const unsigned*>(mapped.pData)[i];
        if (value == (Z << 16 | expected[i]) && published.alpha[i] == 0) continue;
        std::fprintf(stderr, "pixel %zu,%zu expected %04x/%04x, got %08x\n",
            i % Width, i / Width, Z, expected[i], value);
        ok = false;
        break;
    }
    context.Unmap(staging.Get(), 0);
    return ok;
}

bool Run(ID3D11Device& device, ID3D11DeviceContext& context)
{
    Font font;
    BitText text;
    std::unique_ptr<DSurface> target(DSurface::Create_Memory_Surface(Width, Height));
    std::unique_ptr<DSurface> visible(DSurface::Create_Memory_Surface(Width, Height));
    if (!target || !visible) return false;
    ZBuffer depth(Area);
    ABuffer alpha(Area);
    depth.Fill(Z);
    alpha.Fill(0);
    DepthBuffer = &depth;
    AlphaBuffer = &alpha;
    LogicalSurface = CompositeSurface = target.get();
    VisibleSurface = visible.get();

    Pixels expected{}, actual{};
    target->Fill_Rect(Area, Background);
    if (!Draw(font, text, target.get()) || !Read(*target, expected)
        || !Check(expected[Width + 10] == Ink && expected[5 * Width + 10] == 0x07e0
            && expected[10 * Width + 14] == 0 && expected[15 * Width + 14] == Background
            && expected[15 * Width + 21] == (Ink ^ 0x5555), "invalid CPU glyph reference")) return false;

    target->Fill_Rect(Area, Background);
    batch.frameActive = true;
    if (!Draw(font, text, target.get()) || !Check(batch.pending.size() == 12, "missing glyph command")) return false;
    for (const auto& draw : batch.pending) {
        if (draw.command.mode != SceneRasterMode::GlyphMask || draw.command.depthWrite
            || draw.depth || draw.alpha || draw.dest != target.get()) return false;
    }
    font.masks[0][1] ^= 0xff; // queued data must outlive a mutable font
    {
        SpriteLockScope inspect(target.get());
        Pixels blank;
        blank.fill(Background);
        if (!Read(*target, actual) || !Check(actual == blank, "GPU path also painted the CPU surface")) return false;
        SpriteCopyScope copy(visible.get(), Area, target.get(), Area);
        if (!visible->Blit_From(Area, *target, Area)) return false;
        copy.Commit();
    }
    if (!Check(published.commands.size() == 12, "copy dropped text")
        || !Check(Render(device, context, *visible, expected), "glyph raster mismatch")) return false;
    if (!Read(*visible, actual) || !Check(expected == actual, "published CPU replay differs")) return false;
    Flush_Sprite_Batch();
    if (!Read(*target, actual) || !Check(expected == actual, "pending CPU replay differs")) return false;
    font.masks[0][1] ^= 0xff;

    // Losing eligibility after borrowing the lock must materialize the earlier
    // overlapping command first. The later color must win at each set bit.
    target->Fill_Rect(Area, Background);
    font.Lock(target.get());
    font.Blit('X', 2, 1, 0x07e0);
    if (!Check(batch.pending.size() == 1, "first glyph was not deferred")) return false;
    AlphaBuffer = nullptr;
    font.Blit('X', 2, 1, Ink);
    font.UnLock(target.get());
    if (!Check(batch.pending.empty(), "fallback left an older overlapping glyph")
        || !Read(*target, actual) || actual[Width + 2] != Ink) return false;
    AlphaBuffer = &alpha;
    DepthBuffer = nullptr;
    if (text.PrintChar(&font, target.get(), 'X', 3, 1) != 16 || !batch.pending.empty()) return false;
    batch.frameActive = false;
    Clear_Batch();
    LogicalSurface = CompositeSurface = nullptr;
    VisibleSurface = nullptr;
    AlphaBuffer = nullptr;
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2 || (std::strcmp(argv[1], "warp") && std::strcmp(argv[1], "hardware"))) return 2;
    const bool warp = !std::strcmp(argv[1], "warp");
    SetEnvironmentVariableA("YR_X64_GPU_SPRITES", "1");
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    if (FAILED(D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE,
        nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf()))
        || device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) return warp ? 1 : 77;
    if (!Run(*device.Get(), *context.Get())) return 1;
    std::printf("PASS %s: BitFont clipping, styles, RGB565/Z, publication, replay and fallback.\n", argv[1]);
    return 0;
}
