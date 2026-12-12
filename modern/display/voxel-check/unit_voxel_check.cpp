// SPDX-License-Identifier: GPL-3.0-or-later
// Off-screen test using a local installation's Rhino tank VXL, HVA and VPL data.
#define INCLUDE_COM
#include "always.h"
#include "geometry.h"
#include "_convert.h"
#include "_map.h"
#include "_rules.h"
#include "bsurface.h"
#include "ccfile.h"
#include "cd.h"
#include "drive.h"
#include "house.h"
#include "houstype.h"
#include "ini.h"
#include "display.h"
#include "lightcon.h"
#include "mixfile.h"
#include "pk.h"
#include "ramfile.h"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "tactical.h"
#include "unit.h"
#include "unittype.h"
#include "voxdrsys.h"

#include "game/gpu_sprite_batch.cpp"

extern const char Keys[];
extern "C" unsigned char VoxelPaletteTranslateTable[MAX_PALETTE_LOOKUP_ENTRIES][VOXEL_PALETTE_SIZE];
extern void Init_Voxel_Matrices();

namespace {
using namespace YR::Display;
using Microsoft::WRL::ComPtr;

constexpr int Width = 96, Height = 80;
constexpr unsigned short Background = 0x39e7;
const Rect Area(0, 0, Width, Height);
using Pixels = std::array<unsigned, Width * Height>;

struct ColorSetup : DSurface {
    static void Set_RGB565()
    {
        RedRight = 11;
        RedLeft = 3;
        GreenRight = 5;
        GreenLeft = 2;
        BlueRight = 0;
        BlueLeft = 3;
        PrimaryColorMode = COLORMODE_565;
        HalfbrightMask = 0x7bef;
        QuarterbrightMask = 0x39e7;
    }
};

struct Vehicle : UnitClass {
    Vehicle(UnitTypeClass& type, HouseClass& owner) : UnitClass(nullptr, nullptr)
    {
        Class = &type;
        House = &owner;
        Locomotion.Attach(new DriveLocomotionClass);
        Locomotion->Link_To_Object(this);
        PositionCoord = Coord(1664, 1664, 0);
        PrimaryFacing.Set(DirType(DIR_E << 8));
        BarrelPitch.Set(DirType(DIR_E << 8));
        Cloak = UNCLOAKED;
    }

    int Get_Z_Adjust() const override { return -50; }
};

bool Load_Part(VoxelDataStruct& part, const char* vxl, const char* hva)
{
    CCFileClass model(vxl), motion(hva);
    if (!model.Is_Available() || !motion.Is_Available()) {
        std::fprintf(stderr, "Missing %s or %s\n", vxl, hva);
        return false;
    }
    part.VoxLib = new VoxelLibrary(model, 0);
    part.MotLib = new MotionLibrary(motion);
    return !part.VoxLib->Load_Failed() && !part.MotLib->Load_Failed();
}

bool Read(Surface& surface, Pixels& result)
{
    const auto* pixels = static_cast<const unsigned short*>(surface.Lock());
    if (!pixels) return false;
    for (int y = 0; y < Height; ++y) {
        for (int x = 0; x < Width; ++x) {
            const auto z = *reinterpret_cast<const unsigned short*>(DepthBuffer->Get_Buffer_Offset({x, y}));
            result[y * Width + x] = unsigned(z) << 16 | pixels[y * (surface.Stride() / 2) + x];
        }
    }
    surface.Unlock();
    return true;
}

bool Compare_GPU(ID3D11Device& device, ID3D11DeviceContext& context,
    Dx11SpriteRaster& raster, Surface& surface, const Pixels& expected)
{
    std::array<VoxelProjectionInput, 4> projections;
    if (published.voxels.size() > projections.size()) return false;
    std::ranges::transform(published.voxels, projections.begin(), [](const auto& v) { return v->projection; });
    SpriteLockScope lock(&surface);
    const auto* pixels = surface.Lock();
    if (!pixels) return false;
    const SpriteRasterInput input{Width, Height, {}, {}, published.commands,
        published.rows, published.bytes, published.tables, {projections.data(), published.voxels.size()},
        {pixels, static_cast<std::size_t>(surface.Stride()), published.depth, published.alpha}};
    auto* scene = raster.Render(device, context, input);
    surface.Unlock();
    if (!scene) return false;

    ComPtr<ID3D11Resource> resource;
    scene->GetResource(resource.GetAddressOf());
    ComPtr<ID3D11Buffer> buffer, staging;
    if (FAILED(resource.As(&buffer))) return false;
    D3D11_BUFFER_DESC desc{};
    buffer->GetDesc(&desc);
    if (desc.ByteWidth < sizeof(expected)) return false;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.BindFlags = desc.MiscFlags = desc.StructureByteStride = 0;
    if (FAILED(device.CreateBuffer(&desc, nullptr, staging.GetAddressOf()))) return false;
    context.CopyResource(staging.Get(), buffer.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context.Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
    const auto* actual = static_cast<const unsigned*>(mapped.pData);
    const auto different = std::mismatch(expected.begin(), expected.end(), actual).first - expected.begin();
    const bool equal = different == expected.size();
    if (!equal) std::fprintf(stderr, "GPU mismatch at %zux%zu: %08x vs %08x\n",
        different % Width, different / Width, expected[different], actual[different]);
    context.Unmap(staging.Get(), 0);
    return equal;
}

bool Run_Pose(ID3D11Device& device, ID3D11DeviceContext& context, Dx11SpriteRaster& raster,
    Vehicle& unit, DirType facing, const Point2D& point, const Rect& clip, Pixels& expected, bool withShadow = false)
{
    unit.SecondaryFacing.Set(facing);
    const auto draw = [&] { unit.Unit_Draw_Voxel(point, clip, 1200, 0); };
    const auto fill = [&] {
        LogicalSurface->Fill_Rect(Area, Background);
        for (int y = 0; y < Height; ++y) {
            for (int x = 0; x < Width; ++x) {
                const unsigned short z = x % 5 == 0 ? 0 : 0xffff;
                DepthBuffer->Set(DepthBuffer->Get_Buffer_Offset({x, y}), 1, z);
                AlphaBuffer->Set(AlphaBuffer->Get_Buffer_Offset({x, y}), 1, x % 2 ? 127 : 255);
            }
        }
    };

    batch.frameActive = false;
    if (withShadow) {
        // The first draw builds the contour-dependent shadow with the indexed
        // body path. Its cache entry then allows a projection on the next draw.
        fill();
        batch.frameActive = true;
        {
            SpriteBatchScope sprites(LogicalSurface);
            draw();
        }
        if (unit.Class->ShadowVoxelIndex.Count() == 0
            || std::ranges::any_of(batch.pending, [](const auto& pending) { return bool(pending.voxel); })) {
            std::fputs("A cold ground shadow should use the original indexed body\n", stderr);
            return false;
        }
        Flush_Sprite_Batch();
        batch.frameActive = false;
    }
    fill();
    Pixels blank, actual;
    if (!Read(*LogicalSurface, blank)) return false;
    draw();
    if (!Read(*LogicalSurface, expected) || blank == expected) return false;

    fill();
    batch.frameActive = true;
    {
        SpriteBatchScope sprites(LogicalSurface);
        draw();
    }
    if (batch.pending.size() != (withShadow ? 2 : 1) || !batch.pending.front().voxel
        || batch.pending.front().voxel->projection.parts.size() != 3
        || (withShadow && batch.pending.back().command.mode != SceneRasterMode::ShadowSprite)) {
        std::fputs("The vehicle entry point failed to queue the three parts and expected shadow\n", stderr);
        return false;
    }
    // The draw must own both the shared VPL and the mutable normals of each part.
    std::array<std::uint8_t, sizeof(VoxelPaletteTranslateTable)> vpl;
    std::memcpy(vpl.data(), VoxelPaletteTranslateTable, vpl.size());
    std::memset(VoxelPaletteTranslateTable, 0, vpl.size());
    bool copied = false;
    {
        SpriteLockScope inspect(LogicalSurface);
        if (Read(*LogicalSurface, actual) && blank == actual) {
            SpriteCopyScope copy(VisibleSurface, Area, LogicalSurface, Area);
            copied = VisibleSurface->Blit_From(Area, *LogicalSurface, Area);
            if (copied) copy.Commit();
        }
    }
    const bool gpu = copied && published.voxels.size() == 1
        && Compare_GPU(device, context, raster, *VisibleSurface, expected);
    const bool publishedReplay = gpu && Read(*VisibleSurface, actual) && expected == actual;
    Flush_Sprite_Batch();
    const bool pendingReplay = Read(*LogicalSurface, actual) && expected == actual;
    std::memcpy(VoxelPaletteTranslateTable, vpl.data(), vpl.size());
    batch.frameActive = false;
    Clear_Batch();
    return gpu && publishedReplay && pendingReplay;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 3 || (std::strcmp(argv[1], "warp") && std::strcmp(argv[1], "hardware"))) return 2;
    if (!SetCurrentDirectoryA(argv[2])) return 2;
    const bool warp = !std::strcmp(argv[1], "warp");
    SetEnvironmentVariableA("YR_X64_GPU_SPRITES", "1");
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    if (FAILED(D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            &level, 1, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf()))) return warp ? 1 : 77;

    CD::Override_Swap(true);
    RAMFileClass keys(const_cast<char*>(Keys), static_cast<int>(std::strlen(Keys)));
    INIClass ini;
    ini.Load(keys);
    const auto key = ini.Get_PKey(true);
    MixFileClass ra2md("RA2MD.MIX", &key), ra2("RA2.MIX", &key);
    MixFileClass localmd("LOCALMD.MIX", &key), local("LOCAL.MIX", &key);
    MixFileClass cachemd("CACHEMD.MIX", &key), cache("CACHE.MIX", &key);
    MixFileClass conqmd("CONQMD.MIX", &key), conquer("CONQUER.MIX", &key);
    RulesClass rules;
    Rule = &rules;
    static ScenarioClass scenario;
    Scen = &scenario;
    UnitTypeClass type("DX11HTNK");
    if (!Load_Part(type.Voxel, "HTNK.VXL", "HTNK.HVA")
        || !Load_Part(type.AuxVoxel, "HTNKTUR.VXL", "HTNKTUR.HVA")
        || !Load_Part(type.AuxVoxel2, "HTNKBARL.VXL", "HTNKBARL.HVA")) return 1;
    CCFileClass vpl("VOXELS.VPL");
    if (VoxelDrawSystem::Load_VPL_File(vpl)) return 1;
    VoxelDrawSystem::Enable_Lighting();
    Init_Voxel_Matrices();

    Map.MapClass::One_Time();
    Tactical tactical;
    ColorSetup::Set_RGB565();
    std::unique_ptr<DSurface> target(DSurface::Create_Memory_Surface(Width, Height));
    std::unique_ptr<DSurface> visible(DSurface::Create_Memory_Surface(Width, Height));
    if (!target || !visible) return 1;
    LogicalSurface = CompositeSurface = target.get();
    VisibleSurface = visible.get();
    BSurface composite(256, 256, 1);
    composite.Fill(0);
    EightBitSurface = &composite;
    ZBuffer depth(Area);
    ABuffer alpha(Area);
    DepthBuffer = &depth;
    AlphaBuffer = &alpha;
    DepthBuffer->Set_Scroll(200);
    PaletteClass palette(RGBClass(0, 0, 0));
    for (unsigned i = 1; i < 256; ++i) palette[i] = RGBClass(i, i * 17 % 256, i * 23 % 256);
    ConvertClass indices(palette, palette, composite, 1, false);
    EightBitDrawer = &indices;
    ColorScheme scheme;
    scheme.Converter = new LightConvertClass(palette, palette, *target);
    NormalDrawer = scheme.Converter;
    auto* country = new HouseTypeClass("DX11OWNER");
    HouseClass owner(country);
    owner.Scheme = ColorSchemes.Count() - 1;
    PlayerPtr = &owner;
    type.IsTurretEquipped = true;
    type.NoShadow = true;
    type.TurretOffset = 24;
    UseVoxelCache = false;
    Vehicle unit(type, owner);
    Dx11SpriteRaster raster;
    Pixels unshadowed, clipped, shadowed;
    if (!Run_Pose(*device.Get(), *context.Get(), raster, unit, DirType(DIR_N << 8), {43, 38}, Area, unshadowed)
        || !Run_Pose(*device.Get(), *context.Get(), raster, unit, DirType(DIR_S << 8), {13, 37}, Rect(3, 4, 80, 64), clipped)) return 1;
    UseVoxelCache = true;
    type.DisableVoxelCache = true;
    type.NoShadow = false;
    type.Speed = SPEED_TRACK;
    if (!Run_Pose(*device.Get(), *context.Get(), raster, unit, DirType(DIR_N << 8), {43, 38}, Area, shadowed, true)
        || unshadowed == shadowed) return 1;
    type.DisableVoxelCache = false;
    batch.frameActive = true;
    {
        SpriteBatchScope sprites(LogicalSurface);
        unit.Unit_Draw_Voxel({43, 38}, Area, 1200, 0);
    }
    const bool cachedAnimation = type.VoxelIndex.Count() == 1 && type.AuxVoxelIndex.Count() == 1
        && type.AuxVoxel2Index.Count() == 1
        && std::ranges::none_of(batch.pending, [](const auto& pending) { return bool(pending.voxel); });
    Flush_Sprite_Batch();
    batch.frameActive = false;
    Clear_Batch();
    if (!cachedAnimation) {
        std::fputs("Vehicle animation cache did not retain the keyed indexed path\n", stderr);
        return 1;
    }
    std::printf("PASS %s: Rhino draw orders, clipping, ground shadow, keyed animation and both replay paths match CPU RGB565/Z.\n", argv[1]);
    return 0;
}
