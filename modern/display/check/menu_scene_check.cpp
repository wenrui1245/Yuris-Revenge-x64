// SPDX-License-Identifier: GPL-3.0-or-later
// check_surface_write.ps1 -Fixture menu_scene_check. No game or visible window.
#define INCLUDE_COM
#include "always.h"
#include "geometry.h"
#include "globals.h"
#include "goptions.h"
#include "gscreen.h"
#include "game/gpu_sprite_batch.cpp"
#include "game/menu_blit.h"

namespace {
using namespace YR::Display;
using Microsoft::WRL::ComPtr;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); return false; } } while (false)

constexpr int Width = 65, Height = 39;
constexpr unsigned short Ground = 0x3165, Ink = 0xff80, Depth = 0x4321;
const Rect Area(0, 0, Width, Height);
using Pixels = std::array<unsigned short, Width * Height>;

bool Check_GPU(ID3D11Device& device, ID3D11DeviceContext& context, const Pixels& expected)
{
    Dx11SpriteRaster raster;
    SpriteLockScope inspect(VisibleSurface);
    const auto* pixels = VisibleSurface->Lock();
    CHECK(pixels);
    const SpriteRasterInput input{Width, Height, {}, {}, published.commands, published.rows,
        published.bytes, published.tables, {}, {pixels, std::size_t(VisibleSurface->Stride()),
        published.depth, published.alpha}};
    auto* view = raster.Render(device, context, input);
    CHECK(VisibleSurface->Unlock() && view);
    ComPtr<ID3D11Resource> resource;
    view->GetResource(&resource);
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

bool Check_CPU(const Pixels& expected)
{
    const auto* pixels = VisibleSurface->Lock();
    CHECK(pixels);
    const bool ok = !std::memcmp(pixels, expected.data(), sizeof(expected));
    return VisibleSurface->Unlock() && ok;
}

bool Publish_World(ID3D11Device& device, ID3D11DeviceContext& context, Pixels& expected)
{
    Clear_Batch();
    CHECK(CompositeSurface->Fill(Ground));
    batch.frameActive = true;
    CHECK(Try_Queue_Fill(*CompositeSurface, Area, Ink));
    {
        SpriteCopyScope copy(VisibleSurface, Area, CompositeSurface, Area);
        CHECK(copy.Copy_Visible_Base());
        copy.Commit();
    }
    batch.frameActive = false;
    expected.fill(Ink);
    CHECK(published.commands.size() == 1 && published.alpha.empty());
    return Check_GPU(device, context, expected);
}

bool Check_Exit(ID3D11Device& device, ID3D11DeviceContext& context)
{
    DSurface page(Width, Height), crop(Width - 1, Height);
    HiddenSurface = &page;
    // The new shell matches the uncomposited base except for one corner.
    CHECK(page.Fill(Ground) && page.Put_Pixel({0, 0}, 0) && crop.Fill(0));
    Pixels expected;
    CHECK(Publish_World(device, context, expected));
    HWND window = std::exchange(MainWindow, nullptr);
    Update_Visible_Surface(false, HiddenSurface);
    MainWindow = window;
    CHECK(published.commands.size() == 1 && Check_GPU(device, context, expected));
    Update_Visible_Surface(false, HiddenSurface);
    expected.fill(Ground);
    expected.front() = 0;
    // Replay allocates the implicit alpha plane. A full replacement must
    // leave it implicit, even when most raw destination pixels compare equal.
    CHECK(Check_CPU(expected) && published.commands.empty() && published.alpha.empty());
    CHECK(!VisibleSurface->Is_Locked() && !page.Is_Locked());

    // A partial overwrite retains the old right edge, including the overlay.
    CHECK(Publish_World(device, context, expected));
    HiddenSurface = &crop;
    Update_Visible_Surface(false, HiddenSurface);
    for (int y = 0; y < Height; ++y) std::fill_n(expected.data() + y * Width, Width - 1, 0);
    CHECK(Check_CPU(expected) && published.commands.empty());
    HiddenSurface = nullptr;
    return true;
}

bool Check_Pause(ID3D11Device& device, ID3D11DeviceContext& context)
{
    DSurface menu(Width, Height);
    AlternateSurface = &menu;
    CHECK(menu.Fill(0) && menu.Put_Pixel({Width - 1, Height - 1}, Ground));
    // A pointer obtained before entering the dialog must see the writes
    // immediately, even if the caller keeps it beyond Unlock.
    auto* escaped = static_cast<unsigned short*>(VisibleSurface->Lock());
    CHECK(escaped && VisibleSurface->Unlock());
    Pixels expected;
    CHECK(Publish_World(device, context, expected));
    CHECK(menu.Lock() && !Try_Replace_Menu_Backdrop(*VisibleSurface, menu, Area) && menu.Unlock());
    CHECK(published.commands.size() == 1 && Check_GPU(device, context, expected));
    for (const Rect area : {Area, Rect(-1, -2, Width + 3, Height + 4)}) {
        const auto damage = Copy_Menu_Frame(*VisibleSurface, menu, false, area, area);
        expected.fill(0);
        expected.back() = Ground;
        CHECK(damage.edges == UINT64_MAX && !std::memcmp(escaped, expected.data(), sizeof(expected)));
        CHECK(published.commands.empty() && published.alpha.empty() && Check_CPU(expected));
        CHECK(!menu.Is_Locked() && !VisibleSurface->Is_Locked());
        // Cancel and resume. Neither the menu nor a stale color mapping
        // may reappear when the next world frame is published.
        CHECK(Publish_World(device, context, expected));
    }

    // A real partial paint must retain the battlefield everywhere else.
    const Rect part(6, 3, 13, 7);
    Copy_Menu_Frame(*VisibleSurface, menu, false, part, part);
    for (int y = part.Y; y < part.Y + part.Height; ++y)
        std::fill_n(expected.data() + y * Width + part.X, part.Width, 0);
    CHECK(Check_CPU(expected) && published.commands.empty());
    CHECK(Publish_World(device, context, expected));
    CHECK(Check_CPU(expected) && published.commands.empty());
    escaped[0] = 0xdead;
    CHECK(VisibleSurface->Get_Pixel({0, 0}) == 0xdead);
    AlternateSurface = nullptr;
    return true;
}

bool Run(ID3D11Device& device, ID3D11DeviceContext& context)
{
    DSurface world(Width, Height), visible(Width, Height);
    ZBuffer depth(Area);
    ABuffer alpha(Area);
    CHECK(depth.Fill(Depth) && alpha.Fill(127));
    DepthBuffer = &depth;
    AlphaBuffer = &alpha;
    CompositeSurface = &world;
    VisibleSurface = &visible;
    visible.Set_As_Window_Surface();
    Options.IsSidebarOnRight = true;
    const bool ok = Check_Exit(device, context) && Check_Pause(device, context);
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
    const bool warp = !std::strcmp(argv[1], "warp");
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    if (FAILED(D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE,
        nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)) ||
        device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) return 1;
    MainWindow = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, Width, Height, nullptr, nullptr, nullptr, nullptr);
    if (!MainWindow) return 1;
    const bool ok = Run(*device.Get(), *context.Get());
    DestroyWindow(MainWindow);
    MainWindow = nullptr;
    if (!ok) return 1;
    std::printf("PASS %s: exit and pause, full and partial copies, cancel, resume and CPU replay, RGB565/Z.\n", argv[1]);
    return 0;
}
