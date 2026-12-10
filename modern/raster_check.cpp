// SPDX-License-Identifier: GPL-3.0-or-later
#include "iso_extra_blit.h"
#include "raster_rows.h"

#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>

#include "always.h"
#include "blit.h"
#include "bsurface.h"
#include "isotileset.h"

namespace {

void Require(bool passed, const char* message)
{
    if (!passed) {
        throw std::runtime_error(message);
    }
}

void CheckTransparentBlits()
{
    const std::array<unsigned char, 5> source{0, 1, 0, 2, 3};
    std::array<unsigned char, 5> raw{7, 7, 7, 7, 7};
    BlitTrans<unsigned char> transparent;
    transparent.BlitForward(raw.data(), source.data(), static_cast<int>(source.size()));
    Require(raw == std::array<unsigned char, 5>{7, 1, 7, 2, 3}, "transparent byte blit");

    std::array<unsigned short, 256> palette{};
    palette[0] = 0x789a;
    palette[1] = 0x8123;
    palette[2] = 0xa456;
    palette[3] = 0xffff;
    palette[4] = 0x2222;
    std::array<unsigned short, 5> translated{7, 7, 7, 7, 7};
    BlitTransXlat<unsigned short> translation(palette.data());
    translation.BlitForward(translated.data(), source.data(), static_cast<int>(source.size()));
    Require(translated == std::array<unsigned short, 5>{7, 0x8123, 7, 0xa456, 0xffff},
        "paletted 16-bit transparent blit");

    std::array<unsigned char, 256> remap{};
    remap[1] = 4;
    remap[2] = 0;
    remap[3] = 1;
    std::array<unsigned short, 5> remapped{7, 7, 7, 7, 7};
    BlitTransRemapXlat<unsigned short> remapping(remap.data(), palette.data());
    remapping.BlitForward(remapped.data(), source.data(), static_cast<int>(source.size()));
    Require(remapped == std::array<unsigned short, 5>{7, 0x2222, 7, 0x789a, 7},
        "16-bit remap preserves source transparency and skips the retail tail pixel");
    remapping.BlitForward(remapped.data(), source.data() + 1, 1);
    remapping.BlitForward(remapped.data(), source.data() + 1, 0);
    Require(remapped[0] == 7, "empty and single-pixel 16-bit remap");
}

void CheckHicolorFill(int offset, int pitch, int width, int height)
{
    constexpr unsigned char padding = 0x6d;
    constexpr std::uint16_t color = 0xca91;
    alignas(std::uint16_t) std::array<unsigned char, 24> buffer;
    buffer.fill(padding);
    Raster::FillHicolorRows(buffer.data() + offset, pitch, width, height, color);
    auto expected = std::array<unsigned char, 24>{};
    expected.fill(padding);
    for (int row = 0; row < height; ++row) {
        for (int pixel = 0; pixel < width; ++pixel) {
            const int index = offset + row * pitch + pixel * 2;
            expected[index] = 0x91;
            expected[index + 1] = 0xca;
        }
    }
    Require(buffer == expected, "16-bit fill respects width, row stride and guard bytes");
}

template<class Buffer>
void CheckRasterBuffer(std::uint16_t reset)
{
    constexpr int width = 5;
    constexpr int height = 3;
    constexpr auto bytes = width * height * sizeof(std::uint16_t);
    Buffer buffer(Rect(0, 0, width, height));
    auto* surface = buffer.Get_Surface();
    auto* base = static_cast<std::uint16_t*>(surface->Lock());
    Require(base != nullptr, "raster buffer allocation");
    surface->Unlock();
    const auto start = reinterpret_cast<RasterBufferAddress>(base);
    const auto end = start + bytes;
    Require(buffer.Get_Buffer_Offset(Point2D(0, 0)) == start, "buffer start preserves the surface address");
    Require(buffer.Get_Buffer_Offset(Point2D(4, 2)) == end - 2, "last pixel preserves its address");
    Require(buffer.Get_Buffer_End() == end, "buffer end preserves the address");
    Require(buffer.Wrap_Overflow(end + 2) == start + 2, "buffer wraps forward");
    Require(buffer.Wrap_Underflow(start - 2) == end - 2, "buffer wraps backward");
    Require(buffer.Wrap_Overflow(end - 2) == end - 2, "buffer keeps the last valid address");

    buffer.Fill(0x1111);
    buffer.Set(start, 1, 0x2222);
    Require(base[0] == 0x2222 && base[1] == 0x1111, "fill one aligned pixel");
    buffer.Set(end - 2, 1, 0x3333);
    Require(base[width * height - 1] == 0x3333, "fill the last valid pixel");
    buffer.Pan(-1, 0, 0x4444);
    Require(buffer.Get_Buffer_Offset(Point2D(0, 0)) == end - 2, "pan wraps backward");
    buffer.Set(end - 2, 1, 0x3333);
    buffer.Set(start, 1, 0x5555);
    buffer.Update(Rect(0, 0, 2, 1));
    Require(base[width * height - 1] == reset && base[0] == reset, "update writes both halves of the wrap");
    buffer.Pan(1, 0, 0x4444);
    Require(buffer.Get_Buffer_Offset(Point2D(0, 0)) == start, "pan wraps forward");
    std::cout << "Raster buffer address: 0x" << std::hex << start << std::dec << '\n';
}

void CheckAlphaDepthBlit()
{
    const Rect bounds(0, 0, 5, 3);
    ABuffer alpha(bounds);
    ZBuffer depth(bounds);
    alpha.Pan(-1, 0, 0x007f);
    depth.Pan(-1, 0, 0xffff);
    alpha.Set(alpha.Get_Buffer_Offset(Point2D(0, 0)), 1, 0);
    depth.Set(depth.Get_Buffer_Offset(Point2D(1, 1)), 1, 0);

    std::array<unsigned short, 512> palette{};
    palette[1] = 0x1234;
    palette[257] = 0xabcd;
    BlitTransXlatAlphaZReadWrite<unsigned short> blitter(palette.data(), 2);
    std::array<unsigned char, 4> sourcePixels{1, 1, 1, 1};
    std::array<unsigned short, 15> destPixels{};
    BSurface source(2, 2, 1, sourcePixels.data());
    BSurface dest(5, 3, 2, destPixels.data());
    const Rect region(0, 0, 2, 2);

    AlphaBuffer = &alpha;
    DepthBuffer = &depth;
    const bool drawn = Bit_Blit(dest, region, source, region, blitter, 0, ZGRAD_GROUND, 2000);
    DepthBuffer = nullptr;
    AlphaBuffer = nullptr;

    Require(drawn, "blit with the active alpha and depth buffers");
    Require(destPixels[0] == 0x1234 && destPixels[1] == 0xabcd,
        "alpha selects the correct palette on both sides of the wrap");
    Require(destPixels[5] == 0xabcd && destPixels[6] == 0,
        "the second row wraps and existing depth occludes the pixel");
    const auto written = reinterpret_cast<const unsigned short*>(depth.Get_Buffer_Offset(Point2D(1, 0)));
    Require(*written == depth.Get_Scroll_Delta(0), "blit writes depth after wrapping");
}

void CheckIsoExtraBlit(int alphaStart, int depthStart, unsigned short baseDepth)
{
    constexpr int alphaWidth = 6;
    constexpr int depthWidth = 7;
    constexpr int height = 2;
    constexpr int destStride = 6;
    constexpr unsigned short untouched = 0xdead;
    ABuffer alpha(Rect(0, 0, alphaWidth, height));
    ZBuffer depth(Rect(0, 0, depthWidth, height));
    alpha.Fill(0);
    depth.Fill(500);
    const auto alphaBase = alpha.Get_Buffer_Offset(Point2D(0, 0));
    const auto depthBase = depth.Get_Buffer_Offset(Point2D(0, 0));
    const auto address = [](RasterBufferAddress base, int pixel) {
        return base + pixel * sizeof(unsigned short);
    };
    const auto alphaHigh = [&](int offset) {
        alpha.Set(address(alphaBase, (alphaStart + offset) % (alphaWidth * height)), 1, 1);
    };
    alphaHigh(3);
    alphaHigh(alphaWidth);
    const auto equalDepth = static_cast<unsigned short>(baseDepth + 3);
    const auto blockingDepth = static_cast<unsigned short>(baseDepth + 5);
    depth.Set(address(depthBase, depthStart), 1, equalDepth);
    depth.Set(address(depthBase, (depthStart + 2) % (depthWidth * height)), 1, blockingDepth);

    constexpr std::array<unsigned char, 10> pixels{255, 1, 0, 2, 3, 255, 4, 5, 6, 7};
    constexpr std::array<unsigned char, 10> depthPixels{0, 3, 5, 6, 7, 0, 9, 10, 11, 12};
    constexpr std::array<unsigned short, 2> lighting{0, 256};
    std::array<unsigned short, 512> palette{};
    for (int index = 0; index < 256; ++index) {
        palette[index] = 0x1000 + index;
        palette[index + 256] = 0x2000 + index;
    }
    std::array<unsigned short, destStride * height> dest;
    dest.fill(untouched);
    const Raster::IsoExtraBlit blit{pixels.data() + 1, depthPixels.data() + 1, dest.data(),
        palette.data(), lighting.data(), 4, height, 5, destStride * sizeof(unsigned short), baseDepth};
    Raster::DrawIsoExtraWithDepth(blit, alpha, address(alphaBase, alphaStart),
        depth, address(depthBase, depthStart));

    Require(dest == std::array<unsigned short, destStride * height>{
        0x1001, untouched, untouched, 0x2003, untouched, untouched,
        0x2004, 0x1005, 0x1006, 0x1007, untouched, untouched},
        "terrain extra blit preserves equal-depth drawing, lighting, transparency and row padding");
    std::array<unsigned short, depthWidth * height> expectedDepth;
    expectedDepth.fill(500);
    const auto setExpected = [&](int offset, unsigned short value) {
        expectedDepth[(depthStart + offset) % expectedDepth.size()] = value;
    };
    setExpected(0, equalDepth);
    setExpected(2, blockingDepth);
    setExpected(3, static_cast<unsigned short>(baseDepth + 7));
    for (int column = 0; column < 4; ++column) {
        setExpected(depthWidth + column, static_cast<unsigned short>(baseDepth + 9 + column));
    }
    const auto* actualDepth = reinterpret_cast<const unsigned short*>(depthBase);
    Require(std::equal(expectedDepth.begin(), expectedDepth.end(), actualDepth),
        "terrain extra blit writes only visible, opaque depths");
}

void CheckIsoTileFile()
{
    constexpr std::size_t plainRecord = 29;
    constexpr std::size_t extraRecord = plainRecord + 52 + 900;
    constexpr int baseDepthOffset = 52 + 900;
    constexpr int extraImageOffset = baseDepthOffset + 900;
    constexpr int extraDepthOffset = extraImageOffset + 6;
    std::array<unsigned char, extraRecord + extraDepthOffset + 6> bytes{};
    const auto writeWord = [&](std::size_t offset, std::uint32_t value) {
        for (unsigned byte = 0; byte < 4; ++byte) {
            bytes[offset + byte] = static_cast<unsigned char>(value >> (byte * 8));
        }
    };
    writeWord(0, 3);
    writeWord(4, 1);
    writeWord(8, 60);
    writeWord(12, 30);
    writeWord(16, extraRecord);
    writeWord(24, plainRecord);
    writeWord(extraRecord + 8, extraImageOffset);
    writeWord(extraRecord + 12, baseDepthOffset);
    writeWord(extraRecord + 16, extraDepthOffset);
    writeWord(extraRecord + 28, 2);
    writeWord(extraRecord + 32, 3);
    writeWord(extraRecord + 36, 7);
    bytes[extraRecord + 40] = 4;
    bytes[extraRecord + 43] = 42;
    bytes[plainRecord + 52] = 19;
    bytes[extraRecord + extraImageOffset] = 81;

    const auto parse = [&] { return IsoTileSet::From_File_Data(bytes.data(), bytes.size()); };
    const auto* set = parse();
    Require(set && set->Tile_Count() == 3 && set->Pixel_Width() == 60, "TMP dimensions and table");
    const auto* extra = set->Fetch_Record_Pointer(3);
    Require(extra && extra->IsHasExtraData && extra->IsHasZData && extra->IsRandomized
        && extra->Height == 4 && extra->LowColor.Red == 42 && extra->ExtraWidth == 2,
        "unaligned TMP record and header fields");
    const auto* plain = set->Fetch_Record_Pointer_Unsafe(2);
    Require(plain && reinterpret_cast<const unsigned char*>(plain + 1) == bytes.data() + plainRecord + 52
        && *(reinterpret_cast<const unsigned char*>(extra) + extra->ExtraOffset) == 81,
        "TMP offsets resolve in the original buffer");
    Require(!set->Fetch_Record_Pointer(1) && !set->Fetch_Record_Pointer(-1)
        && !set->Fetch_Record_Pointer_Unsafe(3), "sparse and out-of-range TMP slots");
    Require(!IsoTileSet::From_File_Data(bytes.data(), 23)
        && !IsoTileSet::From_File_Data(bytes.data(), bytes.size() - 1),
        "TMP rejects a truncated table and a truncated extra depth plane");
    writeWord(24, 16);
    Require(!parse(), "TMP rejects a record overlapping the offset table");
    writeWord(24, 0xffffffff);
    Require(!parse(), "TMP rejects a record past the end of the file");
    writeWord(24, plainRecord);
    writeWord(extraRecord + 28, 0x7fffffff);
    writeWord(extraRecord + 32, 0x7fffffff);
    Require(!parse(), "TMP rejects out-of-bounds dimensions without multiplying in 32 bits");
}

} // namespace

int main()
{
    try {
        CheckTransparentBlits();
        CheckHicolorFill(0, 8, 3, 3);
        CheckHicolorFill(2, 7, 3, 3);
        CheckHicolorFill(1, 8, 2, 2);
        CheckHicolorFill(3, 6, 1, 2);
        CheckHicolorFill(1, 7, 0, 1);
        CheckHicolorFill(16, -7, 3, 3);
        static_assert(sizeof(RasterBufferAddress) == sizeof(void*));
        CheckRasterBuffer<ABuffer>(0x007f);
        CheckRasterBuffer<ZBuffer>(0xffff);
        CheckAlphaDepthBlit();
        CheckIsoExtraBlit(1, 1, 100);
        CheckIsoExtraBlit(11, 12, 0xfffe);
        CheckIsoTileFile();
        std::cout << "Software raster checks passed (" << sizeof(void*) * 8 << "-bit)\n";
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
