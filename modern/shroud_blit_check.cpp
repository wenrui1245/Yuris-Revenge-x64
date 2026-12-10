// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <array>
#include <cstdio>

#include "always.h"
#include "abuffer.h"
#include "bsurface.h"
#include "msanim.h"
#include "shroud_blit.h"

namespace {

struct ShapeFixture : SHPStruct {
    Rect frame{1, 2, 5, 4};
    mutable std::array<unsigned char, 20> pixels{
        21, 22, 23, 24, 25,
        31, 0, 0xFE, 0xFF, 35,
        41, 0x7F, 43, 44, 45,
        51, 52, 53, 54, 55,
    };
    bool hasPixels = true;
};

constexpr int tacticalTop = 11;
constexpr int width = 7;
constexpr int height = 5;
constexpr unsigned short untouched = 0x1357;
constexpr int fixtureFrame = 9;

}

SHPStruct::~SHPStruct() = default;

Rect SHPStruct::GetFrameBounds(int frameIndex) const
{
    return frameIndex == fixtureFrame ? static_cast<const ShapeFixture&>(*this).frame : RECT_NONE;
}

unsigned char* SHPStruct::GetPixels(int frameIndex) const
{
    const auto& shape = static_cast<const ShapeFixture&>(*this);
    return frameIndex == fixtureFrame && shape.hasPixels ? shape.pixels.data() : nullptr;
}

int main()
{
    ABuffer alpha(Rect(0, tacticalTop, width, height));
    auto* surface = alpha.Get_Surface();
    const auto* buffer = static_cast<const unsigned short*>(surface->Lock());
    surface->Unlock();

    ShapeFixture shape;
    const Point2D origin(-1, 8);
    const Rect clip(1, tacticalTop, 3, 2);
    std::array<unsigned short, width * height> expected;
    const auto verify = [&](const char* test) {
        if (std::equal(expected.begin(), expected.end(), buffer)) {
            return true;
        }
        std::fprintf(stderr, "%s failed\n", test);
        return false;
    };

    alpha.Fill(untouched);
    expected.fill(untouched);
    Raster::DrawShroudFrame(alpha, shape, fixtureFrame, origin, clip, tacticalTop);
    expected[1] = 0;
    expected[3] = 0xFF;
    expected[8] = 0x7F;
    expected[9] = 43;
    expected[10] = 44;
    if (!verify("clipped rows, source stride and transparent marker")) {
        return 1;
    }

    alpha.Pan(-2, 0, untouched);
    alpha.Fill(untouched);
    expected.fill(untouched);
    Raster::DrawShroudFrame(alpha, shape, fixtureFrame, origin, clip, tacticalTop);
    expected[34] = 0;
    expected[1] = 0xFF;
    expected[6] = 0x7F;
    expected[7] = 43;
    expected[8] = 44;
    if (!verify("wrap within a row and advance to the next row")) {
        return 1;
    }

    alpha.Fill(untouched);
    expected.fill(untouched);
    Raster::DrawShroudFrame(alpha, shape, fixtureFrame, origin, Rect(1, tacticalTop, 1, 2), tacticalTop);
    expected[34] = 0;
    expected[6] = 0x7F;
    if (!verify("row ends at the end of the ring")) {
        return 1;
    }

    alpha.Fill(untouched);
    expected.fill(untouched);
    Raster::DrawShroudFrame(alpha, shape, fixtureFrame, origin, Rect(5, tacticalTop, 2, 2), tacticalTop);
    Raster::DrawShroudFrame(alpha, shape, fixtureFrame, origin, Rect(1, tacticalTop, 0, 2), tacticalTop);
    Raster::DrawShroudFrame(alpha, shape, fixtureFrame, origin, Rect(0, tacticalTop - 1, 5, 1), tacticalTop);
    Raster::DrawShroudFrame(alpha, shape, -1, origin, clip, tacticalTop);
    shape.frame = Rect(-2, -2, 5, 4);
    Raster::DrawShroudFrame(alpha, shape, fixtureFrame, Point2D(4, tacticalTop), clip, tacticalTop);
    Raster::DrawShroudFrame(alpha, shape, fixtureFrame, Point2D(3, tacticalTop + 2), clip, tacticalTop);
    shape.hasPixels = false;
    Raster::DrawShroudFrame(alpha, shape, fixtureFrame, Point2D(3, tacticalTop + 1), clip, tacticalTop);
    return verify("touching, empty or out-of-range clip and missing frame data") ? 0 : 1;
}
