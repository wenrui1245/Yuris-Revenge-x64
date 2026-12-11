// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "abuffer.h"
#include "alphalighting.h"
#include "bsurface.h"
#include "iso_extra_blit.h"
#include "isotileset.h"
#include "zbuffer.h"
#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <vector>

// Replace the game shell that owns the tile, conversion table, and viewport.
// The actual Draw_Tile method body and the software surface, ring buffers,
// lighting remap, TMP parser and extra blit all come from production.
class LightConvertClass {
public:
    const int IntensityLevels = 3;
    unsigned short *IntensityTranslator;
};

class IsometricTileTypeClass {
public:
    explicit IsometricTileTypeClass(const IsoTileSet &image) : image(image) {}
    const void *Get_Image_Data() const { return &image; }
    IsometricTileTypeClass *Next_Tile_From_Set(int) { std::abort(); }
    void Draw_Tile(LightConvertClass *, int, Surface &, int, int, Rect, int, int,
        bool, int, bool, bool, bool, signed int) const;

private:
    const IsoTileSet &image;
};

class DSurface {
public:
    static unsigned short Get_Halfbright_Mask() { return 0x7bef; }
};

struct FixtureRules { bool IsBlendedFog; };
constexpr FixtureRules TestRules{false};
const FixtureRules *Rule = &TestRules;
ABuffer *AlphaBuffer;
AlphaLightingRemapInitClass AlphaLightingRemapInit;
Rect TacticalRect(0, 3, 80, 60);

#include "draw_tile_production.inc"

namespace {

constexpr int TileX = 9, TileY = 6, DiamondWidth = 60, DiamondRows = 29, TileHeight = 30;
constexpr int TileElevation = 2;
constexpr int ExtraX = TileX + 4, ExtraY = TileY + DiamondRows;
constexpr int ExtraWidth = 7, ExtraHeight = 4;
constexpr int SurfaceWidth = 88, SurfaceHeight = 64;
constexpr int AlphaWidth = 90, DepthWidth = 94, RingRows = 64;
constexpr unsigned short Untouched = 0xdead;
constexpr int MainBytes = 900, ExtraBytes = ExtraWidth * ExtraHeight;

struct RingOrigin {
    int x = 0;
    int y = 0;

    int Index(int pixelX, int pixelY, int width) const
    {
        const int size = width * RingRows;
        return (size + (pixelY - TacticalRect.Y - y) * width + pixelX - x) % size;
    }
};

struct DrawCase {
    std::string_view name;
    Rect clip;
    bool extra = false;
    bool hasDepth = true;
    RingOrigin alphaOrigin{};
    RingOrigin depthOrigin{};
};

unsigned char DiamondPixel(int index) { return static_cast<unsigned char>(1 + index % 199); }
unsigned char DiamondDepth(int index) { return static_cast<unsigned char>(4 + index % 13); }
unsigned char ExtraPixel(int index) { return static_cast<unsigned char>(index % 5 ? 201 + index : 0); }
unsigned char ExtraDepth(int index) { return static_cast<unsigned char>(2 + index * 2); }
unsigned short ShadeColor(int index, int shade) { return static_cast<unsigned short>(0x1000 * (1 + shade) + index); }

std::vector<unsigned char> MakeTile(bool extra, bool depth)
{
    // TMP header and one 32-bit record offset, with the real packed record type.
    constexpr std::array<std::uint32_t, 5> header{1, 1, DiamondWidth, TileHeight, 20};
    IsoTileRecord record{};
    record.IsHasZData = depth;
    record.IsHasExtraData = extra;
    record.ZDataOffset = depth ? sizeof(record) + MainBytes : 0;
    if (extra) {
        record.X = 3;
        record.Y = 5;
        record.ExtraX = record.X + ExtraX - TileX;
        record.ExtraY = record.Y + ExtraY - TileY;
        record.ExtraWidth = ExtraWidth;
        record.ExtraHeight = ExtraHeight;
        record.ExtraOffset = sizeof(record) + MainBytes + (depth ? MainBytes : 0);
        record.ExtraZOffset = depth ? record.ExtraOffset + ExtraBytes : 0;
    }
    std::vector<unsigned char> bytes(sizeof(header) + sizeof(record) +
        (depth ? 2 : 1) * (MainBytes + (extra ? ExtraBytes : 0)));
    std::memcpy(bytes.data(), header.data(), sizeof(header));
    auto *image = bytes.data() + sizeof(header);
    std::memcpy(image, &record, sizeof(record));
    for (int i = 0; i < MainBytes; ++i) {
        image[sizeof(record) + i] = DiamondPixel(i);
        if (depth) image[record.ZDataOffset + i] = DiamondDepth(i);
    }
    if (extra) {
        for (int i = 0; i < ExtraBytes; ++i) {
            image[record.ExtraOffset + i] = ExtraPixel(i);
            if (depth) image[record.ExtraZOffset + i] = ExtraDepth(i);
        }
    }
    return bytes;
}

void Check(const DrawCase &test)
{
    const auto bytes = MakeTile(test.extra, test.hasDepth);
    const auto *tiles = IsoTileSet::From_File_Data(bytes.data(), bytes.size());
    if (!tiles) std::abort();
    const IsometricTileTypeClass tile(*tiles);

    ABuffer alpha(Rect(0, 0, AlphaWidth, RingRows));
    ZBuffer depth(Rect(0, 5, DepthWidth, RingRows));
    alpha.Pan(-test.alphaOrigin.x, -test.alphaOrigin.y, 0);
    depth.Pan(-test.depthOrigin.x, -test.depthOrigin.y, 0xffff);
    const auto baseDepth = depth.Get_Scroll() + depth.Get_Bounds().Y - TileY - TileHeight -
        TileElevation * TileHeight / 2;
    std::vector<unsigned short> surface(SurfaceWidth * SurfaceHeight, Untouched);
    BSurface dest(SurfaceWidth, SurfaceHeight, 2, surface.data());
    auto expectedPixels = surface;

    auto *alphaPixels = static_cast<unsigned short *>(alpha.Get_Surface()->Lock());
    auto *depthPixels = static_cast<unsigned short *>(depth.Get_Surface()->Lock());
    std::vector<unsigned short> expectedAlpha(AlphaWidth * RingRows);
    std::vector<unsigned short> expectedDepth(DepthWidth * RingRows, test.hasDepth ? 0xffff : 0);
    for (int i = 0; i < AlphaWidth * RingRows; ++i) {
        // Brightness 1000 maps these three values to exact palette rows 0, 1, 2.
        expectedAlpha[i] = static_cast<unsigned short>(127 * ((i + i / 7) % 3));
    }
    if (test.extra && test.hasDepth) {
        const int equal = test.depthOrigin.Index(ExtraX + 1, ExtraY + 1, DepthWidth);
        const int nearer = test.depthOrigin.Index(ExtraX + 2, ExtraY + 1, DepthWidth);
        expectedDepth[equal] = static_cast<unsigned short>(baseDepth + ExtraDepth(8));
        expectedDepth[nearer] = static_cast<unsigned short>(baseDepth + ExtraDepth(9) - 1);
    }
    std::copy(expectedAlpha.begin(), expectedAlpha.end(), alphaPixels);
    std::copy(expectedDepth.begin(), expectedDepth.end(), depthPixels);
    alpha.Get_Surface()->Unlock();
    depth.Get_Surface()->Unlock();

    // Reference: rasterize the complete diamond geometry and rectangle, then
    // apply the viewport predicate per pixel and index the two rings modulo size.
    const auto paint = [&](int x, int y, unsigned char pixel, unsigned char z) {
        const Rect &clip = test.clip;
        if (x < clip.X || y < clip.Y || x >= clip.X + clip.Width || y >= clip.Y + clip.Height) return;
        auto &oldDepth = expectedDepth[test.depthOrigin.Index(x, y, DepthWidth)];
        const auto newDepth = static_cast<unsigned short>(baseDepth + z);
        if (test.hasDepth && newDepth > oldDepth) return;
        if (test.hasDepth) oldDepth = newDepth;
        const auto shade = expectedAlpha[test.alphaOrigin.Index(x, y, AlphaWidth)] / 127;
        expectedPixels[y * SurfaceWidth + x] = ShadeColor(pixel, shade);
    };
    int index = 0;
    for (int row = 0; row < DiamondRows; ++row) {
        const int width = 4 * ((row < 15) ? row + 1 : DiamondRows - row);
        const int left = (DiamondWidth - width) / 2;
        for (int col = 0; col < width; ++col, ++index) {
            paint(TileX + left + col, TileY + row, DiamondPixel(index), DiamondDepth(index));
        }
    }
    if (index != MainBytes) std::abort();
    if (test.extra) {
        for (int i = 0; i < ExtraBytes; ++i) {
            if (ExtraPixel(i)) paint(ExtraX + i % ExtraWidth, ExtraY + i / ExtraWidth, ExtraPixel(i), ExtraDepth(i));
        }
    }

    // Initialize the whole 16-bit index range to make unexpected lookup results
    // deterministic, while only the first three palette rows are valid colors.
    std::vector<unsigned short> palette(65536, Untouched);
    for (int shade = 0; shade < 3; ++shade) {
        for (int color = 0; color < 256; ++color) palette[shade * 256 + color] = ShadeColor(color, shade);
    }
    LightConvertClass drawer{3, palette.data()};
    AlphaBuffer = &alpha;
    DepthBuffer = &depth;
    tile.Draw_Tile(&drawer, 0, dest, TileX, TileY, test.clip, TileElevation, 1000,
        true, 0, false, false, false, 0);
    AlphaBuffer = nullptr;
    DepthBuffer = nullptr;

    const auto mismatch = std::mismatch(surface.begin(), surface.end(), expectedPixels.begin());
    if (mismatch.first != surface.end()) {
        const auto pos = mismatch.first - surface.begin();
        std::fprintf(stderr, "%.*s: pixel (%td, %td), actual %04x, expected %04x\n",
            static_cast<int>(test.name.size()), test.name.data(), pos % SurfaceWidth, pos / SurfaceWidth,
            *mismatch.first, *mismatch.second);
        std::exit(1);
    }
    if (dest.Is_Locked() || !std::equal(expectedDepth.begin(), expectedDepth.end(), depthPixels) ||
        !std::equal(expectedAlpha.begin(), expectedAlpha.end(), alphaPixels)) {
        std::fprintf(stderr, "%.*s: lock balance, depth, or alpha mismatch\n",
            static_cast<int>(test.name.size()), test.name.data());
        std::exit(1);
    }
}

} // namespace

int main(int argc, char **argv)
{
    static_assert(sizeof(void *) == 8);
    const std::array cases{
        DrawCase{"crop", Rect(TileX + 5, TileY + 4, 49, 21)},
        DrawCase{"alpha-wrap", Rect(TileX + 5, TileY + 4, 49, 21), false, true,
            {TileX + 30, TileY + 14 - 3}},
        DrawCase{"depth-wrap", Rect(TileX + 5, TileY + 4, 49, 21), false, true,
            {}, {TileX + 21, TileY + 14 - 3}},
        DrawCase{"extra", Rect(ExtraX + 1, ExtraY + 1, 3, 2), true, true,
            {ExtraX + 2, ExtraY + 1 - 3}, {ExtraX + 3, ExtraY + 1 - 3}},
        DrawCase{"without-depth", Rect(ExtraX, ExtraY, ExtraWidth, ExtraHeight), true, false},
    };
    for (const auto &test : cases) {
        if (argc == 1 || test.name == argv[1]) {
            Check(test);
            std::printf("PASS %.*s\n", static_cast<int>(test.name.size()), test.name.data());
            if (argc > 1) return 0;
        }
    }
    return argc == 1 ? 0 : 2;
}
