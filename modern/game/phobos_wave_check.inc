// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
// Include at file scope before the fixture's anonymous namespace.
#include "wave.h"
#include "zbuffer.h"
#include "_surface.h"
#include "_rect.h"
#include "game/animation_tick.h"
#include <float.h>

namespace YR::Tests {
struct WaveBounds {
    static void Run(void (*check)(bool, const char *))
    {
        check(!YR::Game::Walk_Frame_Due(0, 0) && !YR::Game::Walk_Frame_Due(123, 0),
            "Phobos F04 zero WalkRate disables walk ticks without division");
        bool same = true;
        for (int rate : {1, 2, 5, -1, -3})
            for (int frame = 0; frame < 100; ++frame)
                same &= YR::Game::Walk_Frame_Due(frame, rate) == (frame % rate == 0);
        check(same, "Phobos F04 nonzero walk periods retain their frame schedule");
        WaveClass wave;
        wave.Type = WAVE_SONIC;
        wave.WaveShape.Count = 6;
        _clearfp();
        wave.Draw_NonMagnetic(Coord(1000, 1000, 0), Coord(1000, 1000, 700));
        check(wave.WaveShape.Count == 0 && wave.WaveShape.Vertices == &wave.ActiveWave.StartMiddle &&
            (_statusfp() & (_SW_ZERODIVIDE | _SW_INVALID)) == 0,
            "Phobos F04 vertically aligned wave endpoints suppress geometry before division");
        _clearfp();
        wave.Draw_NonMagnetic(Coord(1000, 1000, 0), Coord(1000, 1000, 0));
        check(wave.WaveShape.Count == 0 && (_statusfp() & (_SW_ZERODIVIDE | _SW_INVALID)) == 0,
            "Phobos F04 coincident wave endpoints leave no stale polygon");
        auto *savedSurface = LogicalSurface;
        auto *savedDepth = DepthBuffer;
        const auto savedRect = TacticalRect;
        const int colors[] = { DSurface::RedRight, DSurface::RedLeft, DSurface::GreenRight,
            DSurface::GreenLeft, DSurface::BlueRight, DSurface::BlueLeft };
        DSurface::RedRight = 11; DSurface::RedLeft = 3;
        DSurface::GreenRight = 5; DSurface::GreenLeft = 2;
        DSurface::BlueRight = 0; DSurface::BlueLeft = 3;
        std::unique_ptr<DSurface> surface(DSurface::Create_Memory_Surface(16,16));
        ZBuffer depth(Rect(0,0,16,16));
        LogicalSurface = surface.get(); DepthBuffer = &depth; TacticalRect = Rect(0,0,16,16);
        wave.StartCoord = Coord(0,0,0);
        wave.WaveStartMiddle = Point2D(0,0);
        wave.WaveEC = 44;
        // Supplying a ready span covers the entire surface. Count=0 leaves this raster untouched.
        // The 16-row Z span reaches the buffer end, selecting the wrapping branch in both directions.
        for (auto direction : {FACING_S, FACING_N}) {
            surface->Fill(0x39e7);
            depth.Fill(0xffff);
            wave.Direction = direction;
            wave.DrawData.BaseY = 0;
            wave.DrawData.Count = 16;
            wave.DrawData.Points = new Point2D[16];
            for (int y = 0; y < 16; ++y) wave.DrawData.Points[y] = Point2D(0,15);
            wave.Draw_Sonic(Point2D(0,0), Rect(0,0,16,16));
            bool margin = true, interior = false;
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) {
                    auto value = surface->Get_Pixel(Point2D(x,y));
                    if (x < 3 || x > 12 || y < 3 || y > 12) margin &= value == 0x39e7;
                    else interior |= value != 0x39e7;
                }
            check(margin && interior, direction == FACING_S ?
                "Phobos F04 top-down wrapping sonic raster preserves its three-pixel sampling margin" :
                "Phobos F04 bottom-up wrapping sonic raster preserves its three-pixel sampling margin");
        }
        LogicalSurface = savedSurface; DepthBuffer = savedDepth; TacticalRect = savedRect;
        DSurface::RedRight = colors[0]; DSurface::RedLeft = colors[1];
        DSurface::GreenRight = colors[2]; DSurface::GreenLeft = colors[3];
        DSurface::BlueRight = colors[4]; DSurface::BlueLeft = colors[5];
    }
};
}
