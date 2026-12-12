// SPDX-License-Identifier: GPL-3.0-or-later
#define INCLUDE_COM
#include "always.h"
#include "display/dx11_page.h"
#include "bitfont.h"
#include "ccfile.h"
#include "cd.h"
#include "draw.h"
#include "dsurface.h"
#include "ini.h"
#include "mixfile.h"
#include "ownrdraw.h"
#include "palette.h"
#include "pk.h"
#include "ramfile.h"
#include "game/gpu_page_art.h"

#include <cstdio>
#include <cstdlib>
#include <string>

extern const char Keys[];
void ODInitMasks();
void __fastcall ODFillRectTrans(Rect*, Surface*, unsigned short, int);
namespace OwnerDraw {
int __fastcall DrawWideText(Surface*, const wchar_t*, LTRBStruct*, BitFont*, unsigned, int, int, int, int, int);
}

namespace {
using namespace YR::Display;
using Microsoft::WRL::ComPtr;

void Check(bool value, const char* stage)
{
    if (value) return;
    std::fprintf(stderr, "FAIL %s\n", stage);
    std::exit(1);
}

struct Colors : DSurface {
    static void Init()
    {
        RedRight = 11;
        RedLeft = 3;
        GreenRight = 5;
        GreenLeft = 2;
        BlueRight = 0;
        BlueLeft = 3;
        PrimaryColorMode = COLORMODE_565;
        ODInitMasks();
        OwnerDraw::Initialize();
    }
};

std::vector<unsigned char> Load(const char* name)
{
    CCFileClass file(name);
    Check(file.Is_Available() && file.Size() > 0, name);
    std::vector<unsigned char> bytes(file.Size());
    Check(file.Read(bytes.data(), int(bytes.size())) == int(bytes.size()), name);
    return bytes;
}

void Compare(ID3D11Device& device, ID3D11DeviceContext& gpu, Dx11Page& layer,
    const GamePage& page, Surface& reference)
{
    Check(layer.Render(device, gpu, page), "record");
    ComPtr<ID3D11Resource> resource;
    layer.View()->GetResource(resource.GetAddressOf());
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = page.size.cx * page.size.cy * 4;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> staging;
    Check(SUCCEEDED(device.CreateBuffer(&desc, nullptr, staging.GetAddressOf())), "staging buffer");
    gpu.CopyResource(staging.Get(), resource.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    Check(SUCCEEDED(gpu.Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)), "test readback");
    const auto* result = static_cast<const unsigned*>(mapped.pData);
    const auto* expected = static_cast<const unsigned short*>(reference.Lock());
    Check(expected != nullptr, "reference lock");
    std::vector<unsigned short> replay(page.size.cx * page.size.cy);
    page.background.Replay(replay.data(), page.size.cx * 2, page.size.cx, page.size.cy);
    page.overlay.Replay(replay.data(), page.size.cx * 2, page.size.cx, page.size.cy);
    for (int y = 0; y < page.size.cy; ++y) {
        for (int x = 0; x < page.size.cx; ++x) {
            const auto p = y * page.size.cx + x;
            const auto color = expected[y * (reference.Stride() / 2) + x];
            if (result[p] != color || replay[p] != color) {
                std::fprintf(stderr, "at %d,%d original=%04x gpu=%04x fallback=%04x\n",
                    x, y, color, result[p], replay[p]);
                std::exit(2);
            }
        }
    }
    reference.Unlock();
    gpu.Unmap(staging.Get(), 0);
}

void Test(ID3D11Device& device, ID3D11DeviceContext& gpu, const std::string& dir)
{
    CD::Override_Swap(true);
    RAMFileClass keys(const_cast<char*>(Keys), static_cast<int>(std::strlen(Keys)));
    INIClass ini;
    ini.Load(keys);
    const auto key = ini.Get_PKey(true);
    MixFileClass langmd((dir + "/LANGMD.MIX").c_str(), &key), language((dir + "/LANGUAGE.MIX").c_str(), &key);
    MixFileClass md((dir + "/RA2MD.MIX").c_str(), &key), base((dir + "/RA2.MIX").c_str(), &key);
    MixFileClass cachemd("CACHEMD.MIX", &key), cache("CACHE.MIX", &key);
    MixFileClass localmd("LOCALMD.MIX", &key), local("LOCAL.MIX", &key);
    MixFileClass conqmd("CONQMD.MIX", &key), conq("CONQUER.MIX", &key);
    MixFileClass genermd("GENERMD.MIX", &key), generic("GENERIC.MIX", &key);
    MixFileClass loadmd("LOADMD.MIX", &key), load("LOAD.MIX", &key);
    Colors::Init();
    BitText text;
    BitText::Instance = &text;
    Check(BitFont::Instance && BitFont::Instance->InternalPTR, "GAME.FNT");
    Dx11Page layer;
    Check(!layer.Begin(device, {0, 600}), "empty page");
    GamePage page;
    page.size = {800, 600};
    Check(layer.Begin(device, page.size), "page shader");
    DSurface original(800, 600, true), scratch(800, 600, true);
    const Rect screen = original.Get_Rect();
    auto palette = Load("MPLSU.PAL");
    for (auto& c : palette) c <<= 2;
    PaletteClass pal(palette.data());
    ConvertClass drawer(pal, pal, original);
    auto back = Load("LS800USTATES.SHP");
    auto bar = Load("PROGBARM.SHP");
    auto* art = reinterpret_cast<SHPStruct*>(back.data());
    auto* progress = reinterpret_cast<SHPStruct*>(bar.data());
    original.Fill(0x1bef);
    page.background.Box(0, 0, 800, 600, 0x1bef);
    Draw_Shape(original, drawer, (ShapeSet*)art, 0, {0, 0}, screen, SHAPE_WIN_REL);
    Check(Page_Shape(page.background, drawer, art, {0, 0}, screen), "loading image");
    Rect shade(9, 153, 407, 128);
    ODFillRectTrans(&shade, &original, 0, 159);
    Page_Box(page.background, shade, 159, PageCommands::Shade);
    auto print = [](Surface& surface) {
        LTRBStruct box{16, 161, 215, 210};
        OwnerDraw::DrawWideText(&surface, L"Loading 30%  \r\nWrap clipped briefing   1234567890",
            &box, BitFont::Instance, 0x95e9a7, 2, 12, 0, 0, 0);
    };
    print(original);
    {
        PageCapture capture(&scratch, &page.background);
        print(scratch);
    }
    Check(!PageCapture::current && page.background.runs.size() < page.background.ops.size(), "batch letters");
    DSurface map(7, 3, true);
    map.Fill(0x55a7);
    map.Put_Pixel({3, 1}, 0xffff);
    const Rect image(506, 401, 211, 137);
    original.Blit_From(image, map, map.Get_Rect(), false, false);
    Check(Page_Bitmap(page.background, image, map), "preview");
    Compare(device, gpu, layer, page, original);
    for (int pct : {0, 1, 33, 99, 100, 12}) {
        page.overlay.Clear();
        scratch.Blit_From(original);
        Rect bounds = progress->GetFrameBounds(0);
        const Rect border(40, 320, bounds.Width + 6, bounds.Height + 6);
        scratch.Draw_Rect(border, 0xbdef);
        Page_Box(page.overlay, border, 0xbdef, PageCommands::Outline);
        Rect clip(43, 323, bounds.Width * pct / 100, bounds.Height);
        Draw_Shape(scratch, drawer, (ShapeSet*)progress, 0, {0, 0}, clip, SHAPE_WIN_REL);
        Check(Page_Shape(page.overlay, drawer, progress, clip.Top_Left(), clip), "clipped bar");
        Compare(device, gpu, layer, page, scratch);
    }
    layer = {};
    Check(!layer.View() && layer.Begin(device, page.size), "restore device objects");
    Compare(device, gpu, layer, page, scratch);
    layer.Reset_Page();
    Check(!layer.View() && !layer.Render(device, gpu, page), "close");
    std::puts("PASS loading artwork, GAME.FNT, dim, preview, progress, fallback and device resources");
}
} // namespace

int main(int argc, char** argv)
{
    Check(argc == 3, "driver and MIX directory");
    const bool hardware = std::strcmp(argv[1], "hardware") == 0;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const auto hr = D3D11CreateDevice(nullptr, hardware ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP,
        nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf());
    if (hardware && FAILED(hr)) return 77;
    Check(SUCCEEDED(hr), "device");
    Test(*device.Get(), *context.Get(), argv[2]);
}
