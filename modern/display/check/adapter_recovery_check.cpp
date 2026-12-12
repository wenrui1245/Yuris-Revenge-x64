// SPDX-License-Identifier: GPL-3.0-or-later
// check_adapter_recovery.ps1 links the Release x64 objects without starting the game.
#define INCLUDE_COM
#include <d3d11.h>
#include <dxgi1_6.h>
#include <array>
#include <cstdio>

#include "../dx11_presenter.h"
#include "game/gpu_sprite_batch.h"

namespace {
enum class Fault { None, Hardware, All };
Fault fault = Fault::None;
unsigned rejectedHardware = 0, rejectedWarp = 0;
bool injectReset = false;

// Fail only calls made by this copy of the presenter. Successful devices,
// including WARP, always come from the system D3D11 runtime.
HRESULT CheckedCreate(IDXGIAdapter* adapter, D3D_DRIVER_TYPE driver, HMODULE software, UINT flags,
    const D3D_FEATURE_LEVEL* levels, UINT count, UINT sdk, ID3D11Device** device,
    D3D_FEATURE_LEVEL* level, ID3D11DeviceContext** context)
{
    if (fault != Fault::None && driver != D3D_DRIVER_TYPE_WARP) {
        ++rejectedHardware;
        return DXGI_ERROR_UNSUPPORTED;
    }
    if (fault == Fault::All) {
        ++rejectedWarp;
        return E_OUTOFMEMORY;
    }
    return D3D11CreateDevice(adapter, driver, software, flags, levels, count, sdk, device, level, context);
}

bool CheckedSubmit(YR::Display::Dx11Presenter& presenter, YR::Display::Rgb565FrameView& frame,
    bool changed, long& result)
{
    const bool submitted = YR::Display::Try_Present_Sprites(presenter, frame, changed, result);
    if (injectReset && submitted && result == S_OK) {
        injectReset = false;
        result = DXGI_ERROR_DEVICE_RESET; // Synthetic status only, never reset a real adapter.
    }
    return submitted;
}
} // namespace

#define D3D11CreateDevice CheckedCreate
#include "../dx11_presenter.cpp"
#undef D3D11CreateDevice
#define Try_Present_Sprites CheckedSubmit
#include "../game_display.cpp"
#undef Try_Present_Sprites

#include "always.h"
#include "geometry.h"
#include "_rect.h"
#include "dsurface.h"
#include "wwmous.h"
#include "game/gpu_sprite_batch.cpp"

namespace YR::Display {
extern thread_local std::size_t shroudUploadBytes;
}

namespace {
using namespace YR::Display;
using Microsoft::WRL::ComPtr;
constexpr int Width = 37, Height = 17, Count = Width * Height;
constexpr unsigned Background = 0x39e7;
const Rect Area(0, 0, Width, Height);
const char* stage = "setup";

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL %s line %d: %s\n", stage, __LINE__, #expr); return false; } } while (false)

bool SameAdapter(const DXGI_ADAPTER_DESC1& a, const DXGI_ADAPTER_DESC1& b)
{
    return a.AdapterLuid.HighPart == b.AdapterLuid.HighPart && a.AdapterLuid.LowPart == b.AdapterLuid.LowPart;
}

HRESULT Preferred(IDXGIFactory6& factory, DXGI_GPU_PREFERENCE order, DXGI_ADAPTER_DESC1& desc)
{
    ComPtr<IDXGIAdapter1> adapter;
    const HRESULT hr = factory.EnumAdapterByGpuPreference(0, order, IID_PPV_ARGS(&adapter));
    if (FAILED(hr)) return hr;
    return adapter->GetDesc1(&desc);
}

bool CheckAdapter(ID3D11Device& device, const DXGI_ADAPTER_DESC1* expected)
{
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIAdapter1> actual;
    DXGI_ADAPTER_DESC1 desc{};
    CHECK(SUCCEEDED(device.QueryInterface(IID_PPV_ARGS(&dxgi))) && SUCCEEDED(dxgi->GetAdapter(&adapter)) &&
        SUCCEEDED(adapter.As(&actual)) && SUCCEEDED(actual->GetDesc1(&desc)));
    std::printf("%s pid=%lu hwnd=%p %ls [%04X:%04X] LUID=%08lX:%08lX FL=%04X software=%u\n",
        stage, GetCurrentProcessId(), static_cast<void*>(MainWindow), desc.Description, desc.VendorId, desc.DeviceId,
        static_cast<DWORD>(desc.AdapterLuid.HighPart), desc.AdapterLuid.LowPart,
        static_cast<unsigned>(device.GetFeatureLevel()), unsigned(bool(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)));
    CHECK(!(desc.Flags & DXGI_ADAPTER_FLAG_REMOTE) && device.GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_0);
    CHECK(device.GetDeviceRemovedReason() == S_OK);
    CHECK(display.presenter.Uses_Warp() == !expected && bool(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == !expected);
    CHECK(!expected || (SameAdapter(desc, *expected) && desc.VendorId == expected->VendorId &&
        desc.DeviceId == expected->DeviceId));
    return true;
}

unsigned Mask(int x, int y)
{
    return (x * 13 + y * 29) & 255;
}

unsigned Ink(unsigned value)
{
    return 0xa000 | (value * 17);
}

bool Publish(ABuffer& alpha)
{
    CHECK(VisibleSurface->Fill_Rect(Area, Background) && alpha.Fill(127));
    batch.frameActive = true;
    {
        auto scope = Capture_Shroud(&alpha, Area);
        auto* target = Raster::Active_Shroud_Mask(alpha);
        CHECK(scope && target);
        std::array<unsigned char, Count> pixels;
        for (int i = 0; i < Count; ++i) pixels[i] = static_cast<unsigned char>(Mask(i % Width, i / Width));
        target->Stamp({Area, {0, 0}, Width, pixels, Raster::ShroudAsset::Shroud, 0, Raster::ShroudOp::Replace});
    }
    batch.frameActive = false;
    CHECK(published.shroud.Capture(Area, Area));
    CHECK(alpha.Fill(42)); // Recovery must use the snapshot, not the live ring.

    // One lit sprite, with a transparent column and a depth-occluded pixel.
    // Publish once. The same CPU inputs must survive all failed/retried draws.
    published.surface = VisibleSurface;
    published.width = Width;
    published.height = Height;
    published.depth.assign(Count, 0xffff);
    published.depth[2 * Width + 3] = 1;
    published.depthContent = {3, 2, 4, 3};
    published.commands.push_back({0, 0, Width, Height, 0, 0, 256, 0, 0, SceneRasterMode::IndexedSprite, 0});
    published.hudStart = 1;
    published.rows.assign(Height, {0, Width, SpriteRasterRow::FlatDepth, 10});
    published.bytes.assign((Width + 3) / 4, 0x01010101u);
    published.bytes[0] = 0x01010100u;
    published.tables.resize(256 + 512);
    for (unsigned i = 0; i < 256; ++i) {
        published.tables[i] = i * 2;
        published.tables[256 + i * 2 + 1] = Ink(i);
    }
    return true;
}

unsigned Bgra(unsigned color)
{
    const auto r = color >> 11, g = color >> 5 & 63, b = color & 31;
    return 0xff000000u | ((r * 8 + r / 4) << 16) | ((g * 4 + g / 16) << 8) | (b * 8 + b / 4);
}

bool Compare(ID3D11Device& device, ID3D11DeviceContext& context, ID3D11View& view, bool mask)
{
    ComPtr<ID3D11Resource> resource;
    view.GetResource(&resource);
    ComPtr<ID3D11Texture2D> texture, staging;
    CHECK(SUCCEEDED(resource.As(&texture)));
    ComPtr<ID3D11Device> owner;
    texture->GetDevice(&owner);
    CHECK(owner.Get() == &device);
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    CHECK(desc.Width == Width && desc.Height == Height &&
        desc.Format == (mask ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_B8G8R8A8_UNORM));
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.BindFlags = desc.MiscFlags = 0;
    CHECK(SUCCEEDED(device.CreateTexture2D(&desc, nullptr, &staging)));
    context.CopyResource(staging.Get(), texture.Get());
    D3D11_MAPPED_SUBRESOURCE data{};
    CHECK(SUCCEEDED(context.Map(staging.Get(), 0, D3D11_MAP_READ, 0, &data)));
    // Test-only full readback of the two tiny planes, respecting GPU row padding.
    for (int y = 0; y < Height; ++y) {
        const auto* row = reinterpret_cast<const unsigned*>(static_cast<const char*>(data.pData) + y * data.RowPitch);
        for (int x = 0; x < Width; ++x) {
            const auto value = Mask(x, y);
            const auto light = value == 0xfe ? 127u : value;
            const auto expected = mask ? light : Bgra(!x || (x == 3 && y == 2) ? Background : Ink(light));
            if (row[x] != expected) {
                std::fprintf(stderr, "%s %s (%d,%d) expected %08X actual %08X\n",
                    stage, mask ? "mask" : "scene", x, y, expected, row[x]);
                context.Unmap(staging.Get(), 0);
                return false;
            }
        }
    }
    context.Unmap(staging.Get(), 0);
    return true;
}

// Inspect the flip-discard target inside the frame callback. Release every
// back-buffer reference before Present and before the next device change.
bool Verify(const DXGI_ADAPTER_DESC1* expected, bool upload)
{
    CHECK(published.uploaded && published.changes.previousRevision && display.presenter.Retains_Sprite_Scene());
    CHECK(published.shroud.Source() && published.commands.size() == 1);
    CHECK(shroudUploadBytes == (upload ? Count : 0));
    ID3D11Device* device;
    ID3D11DeviceContext* context;
    CHECK(display.presenter.Get_Device(device, context) && CheckAdapter(*device, expected));
    ComPtr<ID3D11RenderTargetView> target;
    context->OMGetRenderTargets(1, &target, nullptr);
    auto* mask = published.shroud.Resolve(*device, *context, Width, Height);
    CHECK(target && mask && shroudUploadBytes == (upload ? Count : 0));
    CHECK(Compare(*device, *context, *target.Get(), false) && Compare(*device, *context, *mask, true));
    // Seed the queue's cached device as a live capture would. Release_Sprite_Device
    // must drop it before the very first read on a new device.
    batch.checkedDevice = device;
    return true;
}

bool Frame(const char* name, const DXGI_ADAPTER_DESC1* expected, bool upload)
{
    stage = name;
    shroudUploadBytes = 0;
    const bool reset = injectReset;
    unsigned reads = 0;
    bool verified = false;
    const auto size = Present_Game_Frame(&display, MainWindow, {Width, Height}, [&](const auto& consume) {
        return Read_Window_Frame([&](const auto& frame) {
            ++reads;
            const bool failing = injectReset;
            const bool fresh = !published.uploaded && !published.changes.previousRevision &&
                !display.presenter.Retains_Sprite_Scene() && !batch.checkedDevice;
            consume(frame);
            if (!failing) verified = fresh == upload && frame.pixels[1] == Background && Verify(expected, upload);
        });
    });
    CHECK(size.cx == Width && size.cy == Height && verified && !injectReset && reads == (reset ? 2u : 1u));
    CHECK(!VisibleSurface->Is_Locked() && batch.checkedDevice && batch.checkedDevice->GetDeviceRemovedReason() == S_OK);
    CHECK(display.window == MainWindow && !IsWindowVisible(MainWindow) && !display.recovery.rebuild &&
        !display.recovery.retryAt && display.lastFailure == S_OK && bool(display.hardware.next) == !expected);
    std::printf("  scene=%d mask=%d mismatches=0 mask_upload=%zu reads=%u\n", Count, Count, shroudUploadBytes, reads);
    return true;
}

bool Run(const DXGI_ADAPTER_DESC1& high, const DXGI_ADAPTER_DESC1& low, ABuffer& alpha)
{
    CHECK(SetEnvironmentVariableA("YR_X64_GPU_PREFERENCE", "high-performance"));
    CHECK(Start_Game_Display(MainWindow, Width, Height) == S_OK);
    CHECK(Publish(alpha));
    CHECK(Frame("initial", &high, true));
    CHECK(Frame("retained", &high, false));

    CHECK(SetEnvironmentVariableA("YR_X64_GPU_PREFERENCE", "power-saving"));
    display.recovery.rebuild = true; // Application-requested replacement.
    CHECK(Frame("application-switch", &low, true));

    CHECK(SetEnvironmentVariableA("YR_X64_GPU_PREFERENCE", "high-performance"));
    injectReset = true;
    CHECK(Frame("injected-reset", &high, true));

    fault = Fault::Hardware;
    injectReset = true;
    CHECK(Frame("injected-hardware-failure", nullptr, true));
    CHECK(rejectedHardware && !rejectedWarp && display.hardware.interval == 30000);
    const auto rejected = rejectedHardware;
    display.hardware.next = 1; // Advance only the fixture's deadline, not the clock.
    CHECK(Handle_Game_Present_Timer(MainWindow, presentTimer));
    CHECK(rejectedHardware == rejected + 1 && display.hardware.interval == 60000 && !display.recovery.rebuild);
    CHECK(Frame("failed-probe-retained-WARP", nullptr, false));

    fault = Fault::None;
    CHECK(SetEnvironmentVariableA("YR_X64_GPU_PREFERENCE", "power-saving"));
    display.hardware.next = 1;
    CHECK(Handle_Game_Present_Timer(MainWindow, presentTimer));
    CHECK(display.recovery.rebuild && !display.hardware.next);
    CHECK(Frame("probe-restored", &low, true));

    stage = "injected-all-failed";
    fault = Fault::All;
    display.recovery.rebuild = true;
    unsigned reads = 0;
    const auto unexpectedRead = [&](const auto&) {
        ++reads;
        return false;
    };
    const auto size = Present_Game_Frame(&display, MainWindow, {Width, Height}, unexpectedRead);
    ID3D11Device* device;
    ID3D11DeviceContext* context;
    CHECK(!size.cx && !size.cy && !reads && rejectedHardware > rejected + 1 && rejectedWarp == 1 &&
        display.lastFailure == E_OUTOFMEMORY);
    CHECK(!display.hardware.next && display.recovery.rebuild && display.recovery.retryAt && display.recovery.delay == 500);
    CHECK(!display.presenter.Get_Device(device, context) && !display.presenter.Retains_Sprite_Scene() &&
        display.presenter.Redraw() == E_UNEXPECTED && !published.uploaded && !published.changes.previousRevision &&
        !batch.checkedDevice && published.shroud.Source() && published.commands.size() == 1 && !VisibleSurface->Is_Locked());
    // Hold the deadline in the future so slow test hosts exercise the same guard.
    display.recovery.retryAt = UINT64_MAX;
    const auto delayed = Present_Game_Frame(&display, MainWindow, {Width, Height}, unexpectedRead);
    CHECK(!delayed.cx && !delayed.cy && !reads && rejectedWarp == 1 && display.recovery.retryAt == UINT64_MAX);
    std::printf("%s rejectedHardware=%u rejectedWarp=%u device released, retry deferred, snapshot retained\n",
        stage, rejectedHardware, rejectedWarp);
    fault = Fault::None;
    CHECK(SetEnvironmentVariableA("YR_X64_GPU_PREFERENCE", "high-performance"));
    display.recovery.retryAt = 1;
    CHECK(Frame("retry-restored", &high, true));
    CHECK(display.recovery.delay == 250 && display.hardware.interval == 15000);
    CHECK(Frame("final-retained", &high, false));
    return true;
}
} // namespace

int main()
{
    ComPtr<IDXGIFactory6> factory;
    DXGI_ADAPTER_DESC1 high{}, low{};
    HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr)) hr = Preferred(*factory.Get(), DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, high);
    if (SUCCEEDED(hr)) hr = Preferred(*factory.Get(), DXGI_GPU_PREFERENCE_MINIMUM_POWER, low);
    if (hr == E_NOINTERFACE || hr == DXGI_ERROR_NOT_FOUND) return 77;
    if (FAILED(hr)) {
        std::fprintf(stderr, "DXGI adapter query failed 0x%08lX\n", static_cast<DWORD>(hr));
        return 1;
    }
    if (SameAdapter(high, low) || ((high.Flags | low.Flags) & (DXGI_ADAPTER_FLAG_REMOTE | DXGI_ADAPTER_FLAG_SOFTWARE)))
        return 77;
    SetEnvironmentVariableA("YR_X64_GPU_SPRITES", "1");
    SetEnvironmentVariableA("YR_X64_GPU_TERRAIN", "1");
    SetEnvironmentVariableA("YR_X64_GPU_SHROUD", "1");
    SetEnvironmentVariableA("YR_X64_GPU_SPRITE_TRACE", nullptr);
    SetEnvironmentVariableA("YR_X64_GPU_PATH_TRACE", nullptr);
    SetEnvironmentVariableA("YR_X64_STARTUP_TRACE", nullptr);
    std::unique_ptr<DSurface> surface(DSurface::Create_Memory_Surface(Width, Height));
    if (!surface) return 1;
    MainWindow = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, Width, Height, nullptr, nullptr, nullptr, nullptr);
    if (!MainWindow) return 1;
    VisibleSurface = surface.get();
    surface->Set_As_Window_Surface();
    ABuffer alpha(Area);
    AlphaBuffer = &alpha;
    const bool passed = Run(high, low, alpha);
    Stop_Game_Display();
    published.commands.clear();
    published.shroud.Reset();
    Shroud_Reset(alpha, false);
    AlphaBuffer = nullptr;
    VisibleSurface = nullptr;
    surface.reset();
    DestroyWindow(MainWindow);
    MainWindow = nullptr;
    if (!passed) return 1;
    std::puts("PASS dual adapter recovery in one hidden window (injected failures, no physical removal).");
    return 0;
}
