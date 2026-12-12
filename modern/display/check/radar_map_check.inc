// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the production software area filter with controlled cell colours.
// No window is created. The map probe owns only its raw background surface.
struct RadarReference : RadarClass {
    void Set_Default_Mouse(MouseType, bool) override {}
    bool Override_Mouse_Shape(MouseType, bool) override { return false; }
    void Revert_Mouse_Shape() override {}
    void Mouse_Small(bool) override {}
    MouseType Get_Mouse_Shape() const override { return MouseType{}; }
    RGBClass* Cells() { return BackgroundColors; }
    BSurface& Image() { return *BackgroundSurface; }
};

bool Check_Radar_Map(ID3D11Device& device, ID3D11DeviceContext& context, Dx11SpriteRaster& raster,
    int columns, int rows, int sideX)
{
    constexpr int sw = 168, h = 186, w = sw + 96;
    const Rect cells(0, 0, columns, rows), bounds(0, 0, sw, h), side(sideX, 0, sw, h);
    const Rect worldBounds(0, 0, w - sw, h), screenWorld(sideX ? 0 : sw, 0, w - sw, h);
    auto legacy = std::make_unique<RadarReference>();
    Rect all = cells;
    legacy->Compute_Background(cells, all, false);
    auto* source = legacy->Cells();
    for (int i = 0; i < columns * rows; ++i)
        source[i] = RGBClass((i * 53 + 127) & 255, (i * 71 + 3) & 255, (i * 117 + 47) & 255);
    const Rect local = legacy->Compute_Background(cells, all, false);
    const Rect area((sw - local.Width) / 2, 49, local.Width, local.Height);
    const Rect frame(area.X - 1, area.Y - 1, area.Width + 2, area.Height + 2);
    const float zoom = (std::min)(140.f / columns, 108.f / rows);
    const Rect view(area.X + 8, area.Y + 12, 30, 21);
    const Rect moved(area.X + 31, area.Y + 26, 30, 21);
    const unsigned short border = 0x9fe5;
    const auto make = [](int x, int y) { return std::unique_ptr<DSurface>(DSurface::Create_Memory_Surface(x, y)); };
    auto sidebar = make(sw, h), visible = make(w, h), world = make(w - sw, h), image = make(area.Width, area.Height);
    auto reference = make(w, h), expectedSide = make(sw, h);
    if (!sidebar || !visible || !world || !image || !reference || !expectedSide ||
        !sidebar->Fill(Sidebar) || !visible->Fill(World) || !world->Fill(World) ||
        !image->Fill(0xbad) || !reference->Fill(World) || !expectedSide->Fill(Sidebar)) return false;
    BSurface background(area.Width, area.Height, 2);
    if (!radarCapture.Sample(background, source, columns, rows, local, zoom, true)) return false;
    radarCapture.Attach(image.get());
    std::vector<unsigned short> states(local.Width * local.Height);
    std::vector<unsigned> expected(w * h);
    ZBuffer depth(worldBounds);
    ABuffer alpha(worldBounds);
    depth.Fill(0x2222);
    alpha.Fill(127);
    DepthBuffer = &depth;
    AlphaBuffer = &alpha;
    SidebarSurface = sidebar.get();
    VisibleSurface = visible.get();
    CompositeSurface = world.get();
    batch.frameActive = true;

    // A disjoint retained panel must survive the radar's one-pixel
    // update, camera move, terrain edit and eventual CPU replay.
    if (sideX) {
        auto icon = make(6, 3);
        const Rect slot(7, 3, 6, 3);
        SidebarPanelScope panel(SidebarPanelScope::Credits);
        if (!icon || !icon->Fill(0x591f) || !expectedSide->Fill_Rect(bounds, slot, 0x591f) ||
            !Try_Queue_Panel_Image(*sidebar, *icon, slot, false)) return false;
    }

    const auto dot = [&](int x, int y, int type) {
        states[y * area.Width + x] = static_cast<unsigned short>(type);
        constexpr unsigned data[] = {RadarMap::Ground, RadarMap::Fog, RadarMap::Black,
            RadarMap::House | 0xf57b19, RadarMap::Flash | 0x3c88a1, RadarMap::Ink | 0xef};
        return radarCapture.Set_Dot({x, y}, data[type]);
    };
    for (int y = 0; y < area.Height; ++y) {
        for (int x = 0; x < area.Width; ++x)
            if (!dot(x, y, (x + y) % 13 < 5 ? (x + y) % 13 : 0)) return false;
    }
    auto alert = make(area.Width, area.Height);
    if (!alert) return false;
    PaletteClass houseA(RGBClass(0, 0, 0)), houseB(RGBClass(0, 0, 0));
    houseA[1] = houseA[2] = houseA[3] = RGBClass(241, 64, 122);
    houseB[1] = houseB[2] = houseB[3] = RGBClass(132, 244, 25);
    ConvertClass red(houseA, houseA, *image), green(houseB, houseB, *image);
    const auto draw = [&](const Rect& camera, const Rect& dirty, bool newDevice = false, int alarm = 0) {
        RadarOverlayScope effects(image.get());
        for (int y = 0; y < area.Height; ++y) {
            for (int x = 0; x < area.Width; ++x) {
                unsigned color = legacy->Image().Get_Pixel({x, y});
                const auto rgb = DSurface::Deconstruct_Hicolor_Pixel(color);
                switch (states[y * area.Width + x]) {
                case 1: color = DSurface::Build_Hicolor_Pixel(rgb.Get_Red()/2, rgb.Get_Green()/2, rgb.Get_Blue()/2); break;
                case 2: color = 0; break;
                case 3: color = DSurface::Build_Hicolor_Pixel(245, 123, 25); break;
                case 4: color = ~DSurface::Build_Hicolor_Pixel(60, 136, 161); break;
                case 5: color = 0xef; break;
                }
                expectedSide->Put_Pixel({area.X + x, area.Y + y}, color);
            }
        }
        if (alarm) {
            if (!alert->Blit_From(local, *expectedSide, area)) return false;
            const RGBClass from(alarm == 3 ? 0 : 255, alarm == 1 ? 0 : 255, alarm == 2 ? 0 : 255);
            const RGBClass to(alarm == 3 ? 0 : 128, alarm == 1 ? 0 : 128, alarm == 2 ? 0 : 128);
            const Point2D vertices[] = {{-10, 14}, {40, 77}, {62, 12}, {26, -9}, {-10, 14},
                {17, 22}, {17, 65}, {91, 65}, {91, 0}, {91, 0}, {49, 42}, {43, 1}, {123, 13}, {165, 12}};
            float step = alarm == 3 ? -0.02391f : 0.0625f, phase = 0.914f;
            float expectedStep = step, expectedPhase = phase;
            for (unsigned i = 1; i < std::size(vertices); ++i) {
                alert->Draw_Ping_Pong_Gradient_Line(local, vertices[i-1], vertices[i], from, to,
                    expectedStep, expectedPhase);
                if (!RadarOverlayScope::Line(*image, vertices[i-1], vertices[i], from, to, step, phase) ||
                    step != expectedStep || phase != expectedPhase) return false;
            }
            if (alarm != 2) {
                Shape raw(false), rle(true);
                const auto beacon = [&](ConvertClass& ui, const Shape& shape, Point2D at) {
                    Draw_Shape(*alert, ui, shape.Get(), 0, at, local, ShapeFlags_Type(0x600));
                    return RadarOverlayScope::Beacon(*image, ui, shape.Get(), 0, at, local);
                };
                if (!beacon(red, rle, {1, 1}) || !beacon(red, raw, {17, 40}) ||
                    !beacon(green, rle, {19, 40}) || !beacon(red, raw, {area.Width - 1, area.Height - 1})) return false;
            }
            if (!expectedSide->Blit_From(area, *alert, local)) return false;
        }
        expectedSide->Draw_Rect(camera, border);
        expectedSide->Draw_Rect(frame, border);
        if (!reference->Blit_From(side, *expectedSide, bounds) || !Read(*reference, expected)) return false;
        if (!Try_Queue_Radar_Map(*sidebar, *image, area, dirty, camera, border) ||
            !Blit_Sidebar_Hud(*visible, dirty + side.Top_Left(), *sidebar, dirty) ||
            !sidebarCopy.pending || !sidebarCopy.Radar()) {
            std::fprintf(stderr, "radar copy not deferred, dirty %d %d %dx%d, alarm %d\n",
                dirty.X, dirty.Y, dirty.Width, dirty.Height, alarm);
            return false;
        }
        {
            SpriteCopyScope copy(visible.get(), screenWorld, world.get(), worldBounds);
            if (!visible->Blit_From(screenWorld, *world, worldBounds, false, true)) return false;
            copy.Commit();
        }
        const unsigned mapIndex = sideX ? 1u : 0u;
        if (sidebarCopy.pending || published.commands.size() <= mapIndex ||
            (sideX && published.commands.front().mode != SceneRasterMode::HudImage) ||
            published.commands[mapIndex].mode != SceneRasterMode::Radar)
            return false;
        SpriteLockScope lock(visible.get(), sidebar.get());
        if (image->Get_Pixel({3, 4}) != 0xbad || sidebar->Get_Pixel(area.Top_Left()) != Sidebar ||
            sidebar->Get_Pixel(frame.Top_Left()) != Sidebar ||
            visible->Get_Pixel(frame.Bottom_Right() + side.Top_Left()) != Sidebar ||
            visible->Get_Pixel(area.Top_Left() + side.Top_Left()) != Sidebar) {
            std::fprintf(stderr, "prepainted radar or frame, alarm %d\n", alarm);
            return false;
        }
        const auto* pixels = visible->Lock();
        if (!pixels) return false;
        for (unsigned i = 0; i < expected.size(); ++i)
            expected[i] = (expected[i] & 65535u) | ((published.depth.empty() ? 0xffffu : published.depth[i]) << 16);
        const SpriteRasterInput input{w, h, {}, {}, published.commands, published.rows, published.bytes,
            published.tables, {}, {pixels, std::size_t(visible->Stride()), published.depth, published.alpha},
            sidebarCopy.Radar()};
        Dx11SpriteRaster fresh;
        const bool same = Compare(device, context, newDevice ? fresh : raster, input, expected);
        if (!same) std::fprintf(stderr, "alarm %d, %zu commands\n", alarm, published.commands.size());
        visible->Unlock();
        return same;
    };

    bool ok = draw(view, bounds);
    const auto first = radarCapture.Snapshot();
    const Point2D p(4, 5);
    const auto old = first.Resolve(p.X + p.Y * area.Width);
    ok = ok && dot(4, 5, 5) && first.Resolve(p.X + p.Y * area.Width) == old &&
        draw(view, Rect(p + area.Top_Left(), 1, 1)) && draw(moved, Union(view, moved));
    source[23 + 28 * columns] = RGBClass(0, 255, 239);
    Rect update(23, 28, 2, 1);
    const Rect patch = legacy->Compute_Background(cells, update, false);
    ok = ok && radarCapture.Sample(background, source, columns, rows, patch, zoom, false) &&
        draw(moved, patch + area.Top_Left()) && draw(moved, bounds, true) &&
        draw(moved, area, false, 1) && draw(moved, area, false, 2) && draw(moved, area) &&
        draw(moved, area, false, 3);
    if (ok) {
        const auto stable = radarCapture.Snapshot();
        ok = dot(1, 1, 4) && dot(2, 1, 3) && stable.dots != radarCapture.Snapshot().dots;
        radarCapture.Reset();
        // Replay must use the last published version even after changing maps.
        Hide_Sidebar_Hud();
        std::vector<unsigned> replay(w * h);
        ok = ok && !sidebarPips && !sidebarCopy.pass && Read(*visible, replay);
        for (unsigned i = 0; ok && i < expected.size(); ++i) {
            ok = (replay[i] & 65535u) == (expected[i] & 65535u);
            if (!ok) std::fprintf(stderr, "radar replay mismatch %u %u\n", i%w, i/w);
        }
    }
    Hide_Sidebar_Hud();
    radarCapture.Reset();
    batch.frameActive = false;
    Clear_Batch();
    Forget_Sprite_Surface(visible.get());
    CompositeSurface = nullptr;
    SidebarSurface = nullptr;
    VisibleSurface = nullptr;
    DepthBuffer = nullptr;
    AlphaBuffer = nullptr;
    std::printf("%s radar %dx%d -> %dx%d, RGB565, fog, shroud, house/flash, patch, scroll, alarms, beacons, cold upload, replay.\n",
        ok ? "PASS" : "FAIL", columns, rows, area.Width, area.Height);
    return ok;
}
