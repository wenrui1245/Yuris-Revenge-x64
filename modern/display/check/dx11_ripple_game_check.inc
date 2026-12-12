// SPDX-License-Identifier: GPL-3.0-or-later
// Compare the actual ionblast.cpp entry point on both sides of the frame gate.
int CheckRippleGame(Device& owner)
{
    SceneFormat::Set565();
    constexpr int w = 233, h = 145;
    const Rect full(0, 0, w, h);
    Tactical tactical;
    TacticalRect = TacticalDimensions = Rect(5, 3, w, h - 12);
    ZBuffer depth(TacticalRect);
    ABuffer light(TacticalRect);
    std::unique_ptr<DSurface> src(DSurface::Create_Memory_Surface(w, h));
    std::unique_ptr<DSurface> dst(DSurface::Create_Memory_Surface(w, h));
    if (!src || !dst) return Fail("ion blast", "surfaces");
    DepthBuffer = &depth;
    AlphaBuffer = &light;
    LogicalSurface = CompositeSurface = src.get();
    VisibleSurface = dst.get();
    struct Reset {
        int detail = Options.DetailLevel;
        ~Reset()
        {
            batch.frameActive = false;
            Clear_Batch();
            Forget_Sprite_Surface(VisibleSurface);
            LogicalSurface = VisibleSurface = CompositeSurface = nullptr;
            DepthBuffer = nullptr;
            AlphaBuffer = nullptr;
            IonBlastClass::Clear_All();
            Options.DetailLevel = detail;
        }
    } reset;
    IonBlastClass::One_Time();
    IonBlastClass::Clear_All();
    IonBlastClass::One_Time();
    const Coord at(640, 640, 0);
    const auto middle = tactical.Coord_To_Pixel_Absolute(at);
    IonBlastClass first(at), second(at + Coord(85, -85, 0));
    first.DisableIonBeam = second.DisableIonBeam = true;
    for (int i = 0; i < 4; ++i) second.AI();
    if (!depth.Fill(65535) || !light.Fill(127)) return Fail("ion blast", "planes");
    depth.Pan(-4, 0, 65535);
    depth.Pan(0, -3, 65535);
    Scene base(w, h, 0);
    base.command.mode = SceneRasterMode::Ripple;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            base.color[y * base.stride + x] = static_cast<unsigned short>((y * w + x) * 19937u);
            const int row = y - TacticalRect.Y;
            const bool masked = row >= 0 && row < TacticalRect.Height && x % 5 == 2;
            if (masked) depth.Set(depth.Get_Buffer_Offset({x, row}), 1, 1);
            base.depth[y * w + x] = masked ? 1 : 65535;
        }
    }
    Dx11SpriteRaster raster;
    auto reference = base;
    Options.DetailLevel = 2;
    for (int frame = 1; frame <= 23; ++frame) {
        first.AI();
        second.AI();
        if (frame != 2 && frame != 6 && frame != 12 && frame != 23) continue;
        tactical.TacPixelX = middle.X - (frame == 12 ? 1 : w / 2);
        tactical.TacPixelY = middle.Y - (frame == 23 ? 8 : h / 2);
        for (const bool gpu : {false, true}) {
            Clear_Batch();
            batch.frameActive = false;
            auto* pixels = static_cast<unsigned short*>(src->Lock());
            if (!pixels) return Fail("ion blast", "source lock");
            for (int y = 0; y < h; ++y)
                std::copy_n(base.color.data() + y * base.stride, w, pixels + y * w);
            src->Unlock();
            batch.frameActive = gpu;
            IonBlastClass::Draw_All();
            if (!gpu) {
                pixels = static_cast<unsigned short*>(src->Lock());
                if (!pixels) return Fail("ion blast", "reference lock");
                for (int y = 0; y < h; ++y)
                    std::copy_n(pixels + y * w, w, reference.color.data() + y * base.stride);
                src->Unlock();
                if (base.color == reference.color) return Fail("ion blast", "empty CPU reference");
                continue;
            }
            {
                SpriteCopyScope copy(dst.get(), full, src.get(), full);
                if (!copy.Copy_Visible_Base()) return Fail("ion blast", "publish base");
                copy.Commit();
            }
            if (published.commands.size() != 2 || published.depth != base.depth)
                return Fail("ion blast", "missing ordered command or depth");
            if (!published.alpha.empty() || published.shroud.Source())
                return Fail("ion blast", "neutral alpha unexpectedly materialized");
            auto input = base.Native({});
            input.commands = published.commands;
            input.rows = published.rows;
            input.bytes = published.bytes;
            input.tables = {};
            input.planes.depth = published.depth;
            input.planes.alpha = published.alpha;
            const auto bytes = base.PlaneBytes();
            if (CheckRender(raster, owner, reference, input, {bytes, bytes}, "ion blast vs CPU")) return 1;
            auto replay = base.color;
            if (!Replay_Published(replay.data(), int(base.stride)) || replay != reference.color)
                return Fail("ion blast", "replay after clipping");
        }
    }
    return 0;
}
