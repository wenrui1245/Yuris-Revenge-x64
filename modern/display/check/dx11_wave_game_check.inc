// SPDX-License-Identifier: GPL-3.0-or-later
// Use real polygon spans, sine tables, WaveClass::Draw_It and the wrapped Z ring.
int CheckWaveGame(Device& owner)
{
    constexpr int w = 267, h = 151;
    const Rect full(0, 0, w, h);
    SceneFormat::Set565();
    static ScenarioClass scenario;
    Scen = &scenario;
    RulesClass rules;
    Rule = &rules;
    Tactical tactical;
    TacticalRect = TacticalDimensions = full;
    ZBuffer depth(full);
    ABuffer light(full);
    std::unique_ptr<DSurface> src(DSurface::Create_Memory_Surface(w, h));
    std::unique_ptr<DSurface> dst(DSurface::Create_Memory_Surface(w, h));
    if (!src || !dst) return Fail("wave game", "surfaces");
    DepthBuffer = &depth;
    AlphaBuffer = &light;
    LogicalSurface = CompositeSurface = src.get();
    VisibleSurface = dst.get();
    struct Cleanup {
        ~Cleanup()
        {
            batch.frameActive = false;
            Clear_Batch();
            Forget_Sprite_Surface(VisibleSurface);
            LogicalSurface = VisibleSurface = CompositeSurface = nullptr;
            DepthBuffer = nullptr;
            AlphaBuffer = nullptr;
            Rule = nullptr;
            Scen = nullptr;
        }
    } cleanup;
    InfantryClass emitter;
    WeaponTypeClass custom("WaveFixture");
    custom.Effects.HasWaveColor = custom.Effects.HasWaveIntensity = true;
    custom.Effects.WaveColor[0] = 62;
    custom.Effects.WaveColor[1] = -27;
    custom.Effects.WaveColor[2] = 30;
    custom.Effects.WaveIntensity[0] = 602;
    custom.Effects.WaveIntensity[1] = 128;
    custom.Effects.WaveIntensity[2] = -64;
    const Coord origin(2560, 2560, 0);
    const auto middle = tactical.Coord_To_Pixel_Absolute(origin);
    tactical.TacPixelX = middle.X - w / 2;
    tactical.TacPixelY = middle.Y - h / 2;
    if (!depth.Fill(65535) || !light.Fill(127)) return Fail("wave game", "rings");
    Dx11SpriteRaster raster;
    Scene base(w, h, 0);
    base.command.mode = SceneRasterMode::Wave;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            base.color[y * base.stride + x] = static_cast<unsigned short>((y * w + x) * 19937u);
            base.depth[y * w + x] = x % 7 == 0 ? depth.Get_Scroll_Delta(y) - 2 : 65535;
        }
    }
    auto reference = base;
    for (int test = 0; test < 8; ++test) {
        if (test == 4) depth.Pan(0, -76, 65535);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                depth.Set(depth.Get_Buffer_Offset({x, y}), 1, base.depth[y * w + x]);
        const auto type = WaveType(test % 4);
        const Coord end = origin + (test < 4 ? Coord(512, -374, 0) : Coord(-617, 199, 0));
        WaveClass wave(end, origin, &emitter, type, nullptr, 0, test < 4 ? nullptr : &custom);
        const Point2D point(w / 2, h / 2);
        const Rect clip(49, 33, 149, 66);
        for (const bool capture : {false, true}) {
            Clear_Batch();
            batch.frameActive = false;
            auto* pixels = static_cast<unsigned short*>(src->Lock());
            if (!pixels) return Fail("wave game", "source lock");
            for (int y = 0; y < h; ++y)
                std::copy_n(base.color.data() + y * base.stride, w, pixels + y * w);
            src->Unlock();
            batch.frameActive = capture;
            wave.Draw_It(point, clip);
            if (!capture) {
                pixels = static_cast<unsigned short*>(src->Lock());
                if (!pixels) return Fail("wave game", "reference lock");
                for (int y = 0; y < h; ++y)
                    std::copy_n(pixels + y * w, w, reference.color.data() + y * base.stride);
                src->Unlock();
                if (base.color == reference.color) return Fail("wave game", "empty CPU reference");
                continue;
            }
            {
                SpriteCopyScope copy(dst.get(), full, src.get(), full);
                if (!copy.Copy_Visible_Base()) return Fail("wave game", "copy");
                copy.Commit();
            }
            if (published.commands.size() != 1 || published.commands.front().mode != SceneRasterMode::Wave ||
                published.depth != base.depth) return Fail("wave game", "lost command or Z");
            if (!published.alpha.empty() || published.shroud.Source())
                return Fail("wave game", "neutral alpha unexpectedly materialized");
            auto input = base.Native({});
            input.commands = published.commands;
            input.rows = published.rows;
            input.bytes = published.bytes;
            input.tables = {};
            input.planes.depth = published.depth;
            input.planes.alpha = published.alpha;
            const auto bytes = base.PlaneBytes();
            if (CheckRender(raster, owner, reference, input, {bytes, bytes}, "WaveClass vs CPU")) return 1;
            auto replay = base.color;
            if (!Replay_Published(replay.data(), int(base.stride)) || replay != reference.color)
                return Fail("wave game", "copy/replay differs");
        }
    }
    return 0;
}
