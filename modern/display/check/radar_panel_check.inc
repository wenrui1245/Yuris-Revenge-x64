// SPDX-License-Identifier: GPL-3.0-or-later
bool Check_Radar_Sequence(ID3D11Device& device, ID3D11DeviceContext& context,
    Dx11SpriteRaster& raster, int side, PaletteClass& uiPalette, PaletteClass& radarPalette,
    const ShapeSet* top, const ShapeSet* anim, const ShapeSet* first, const ShapeSet* second)
{
    constexpr int w = 168, h = 232;
    const Rect bounds(0, 0, w, h), window(0, 48, w, 110);
    const Rect area(14, 49, 140, 108), view(71, 103, 49, 31), frame(13, 48, 142, 110);
    const Point2D header(0, 16), position(side ? 14 : 11, side ? 21 : 20);
    const auto make = [](int x, int y) { return std::unique_ptr<DSurface>(DSurface::Create_Memory_Surface(x, y)); };
    auto sidebar = make(w, h), visible = make(w, h), reference = make(w, h), image = make(area.Width, area.Height);
    if (!sidebar || !visible || !reference || !image || anim->Get_Count() < 33 ||
        first->Get_Count() < 2 || second->Get_Count() < 2 ||
        !sidebar->Fill(Sidebar) || !visible->Fill(Sidebar) || !reference->Fill(Sidebar)) return false;
    ConvertClass ui(uiPalette, uiPalette, *sidebar, 1, false);
    ConvertClass colors(radarPalette, radarPalette, *sidebar, 1, false);
    ShapeButtonClass briefing, options;
    const int origin = side ? 632 : 0;
    const auto setup = [&](ShapeButtonClass& button, const ShapeSet* shape, int x) {
        button.Set_Shape(shape);
        button.Set_Position(origin + x, position.Y);
        button.DrawOffset = Point2D(-origin, 0);
        button.DrawOnSidebar = true;
        button.ShapeDrawer = &ui;
        button.ReflectButtonState = false;
    };
    setup(briefing, first, position.X);
    setup(options, second, position.X + 72);
    BSurface ground(area.Width, area.Height, 2);
    std::vector<RGBClass> cells(area.Width * area.Height, RGBClass(128, 64, 32));
    if (!radarCapture.Sample(ground, cells.data(), area.Width, area.Height, ground.Get_Rect(), 1.f, true)) return false;
    radarCapture.Attach(image.get());
    ZBuffer depth(bounds);
    ABuffer alpha(bounds);
    DepthBuffer = &depth;
    AlphaBuffer = &alpha;
    SidebarDrawer = &ui;
    SidebarSurface = sidebar.get();
    VisibleSurface = visible.get();
    batch.frameActive = true;
    std::vector<unsigned> base(w * h), expected(w * h);
    // LoadWholeFileEx returns lazy references in the game. A raw MIX buffer
    // skips the very first call through the pip, header, buttons and animation.
    SHPReference pip("POWERP.SHP"), topRef("TOP.SHP"), diplo("DIPLOBTN.SHP"), opt("OPTBTN.SHP"),
        movie(side == 2 ? "RADARY.SHP" : "RADAR.SHP");
    const auto shape = [](const SHPReference& ref) { return reinterpret_cast<const ShapeSet*>(&ref); };
    const auto cold = [&]() {
        const Point2D meter(side ? 0 : 5, 227);
        setup(briefing, shape(diplo), position.X);
        setup(options, shape(opt), position.X + 72);
        SurfaceWork work;
        surfaceWork = &work;
        Begin_Sidebar_Pips(*sidebar);
        if (!Try_Queue_Sidebar_Pip(*sidebar, ui, shape(pip), 0, meter, bounds))
            Draw_Shape(*sidebar, ui, shape(pip), 0, meter, bounds, SHAPE_WIN_REL);
        if (!Queue_Radar_Header(*sidebar, ui, shape(topRef), header, briefing, options)) {
            Draw_Shape(*sidebar, ui, shape(topRef), 0, header, bounds);
            briefing.Draw_Me(true);
            options.Draw_Me(true);
        }
        if (!Queue_Radar_Animation(*sidebar, colors, shape(movie), 0, window.Top_Left()))
            Draw_Shape(*sidebar, colors, shape(movie), 0, window.Top_Left(), bounds);
        surfaceWork = nullptr;
        std::printf("Side %d first MIX references: %zu bit blits, %zu pixels.\n", side, work.blit.calls, work.blit.pixels);
        if (work.blit.calls || !pip.Loaded || !topRef.Loaded || !diplo.Loaded || !opt.Loaded || !movie.Loaded ||
            !sidebarPips || !sidebarPips->shapes || !sidebarPips->header || !sidebarPips->animation ||
            sidebarPips->header->commands.size() != 3 || !briefing.IsDrawn || !options.IsDrawn) return false;
        Draw_Shape(*reference, ui, shape(pip), 0, meter, bounds, SHAPE_WIN_REL);
        setup(briefing, first, position.X);
        setup(options, second, position.X + 72);
        // Neither the deferred upload nor replay may depend on an open MIX buffer.
        pip.Unload();
        topRef.Unload();
        diplo.Unload();
        opt.Unload();
        movie.Unload();
        return true;
    };
    const auto check = [&](int step) {
        const bool changed = step == 0 || step == 16 || step == 48;
        if (changed) {
            briefing.IsPressed = step == 16;
            options.IsPressed = step == 48;
            SidebarSurface = reference.get();
            Draw_Shape(*reference, ui, top, 0, header, bounds);
            if (!briefing.Draw_Me(true) || !options.Draw_Me(true)) return false;
            SidebarSurface = sidebar.get();
            briefing.IsDrawn = options.IsDrawn = false;
            if (step && (!Queue_Radar_Header(*sidebar, ui, top, header, briefing, options) ||
                !briefing.IsDrawn || !options.IsDrawn)) return false;
        }
        const int index = step <= 32 ? step : 64 - step;
        Draw_Shape(*reference, colors, anim, index, window.Top_Left(), bounds);
        if (step && !Queue_Radar_Animation(*sidebar, colors, anim, index, window.Top_Left())) {
            std::fprintf(stderr, "queue failed\n");
            return false;
        }
        // A forced redraw between timer ticks repeats the same transparent
        // frame. It must neither deepen the stack nor bake it into the base.
        if (!sidebarPips || !sidebarPips->animation) return false;
        const auto retained = sidebarPips->animation;
        for (int tick = 1; tick < 4; ++tick) {
            if (!Queue_Radar_Animation(*sidebar, colors, anim, index, window.Top_Left()) ||
                !sidebarPips || sidebarPips->animation != retained) return false;
        }
        if (step == 32) {
            if (!reference->Fill_Rect(bounds, area, 0) ||
                !Try_Queue_Radar_Map(*sidebar, *image, area, area, view, 0xdefa)) return false;
            reference->Draw_Rect(view, 0xdefa);
            reference->Draw_Rect(frame, 0xdefa);
        }
        const Rect dirty = changed ? bounds : window;
        if (!Read(*reference, expected) || !Blit_Sidebar_Hud(*visible, dirty, *sidebar, dirty) ||
            !sidebarCopy.pending || !sidebarCopy.pass || !sidebarCopy.pass->animation ||
            !sidebarCopy.pass->header || sidebarCopy.pass->header->commands.size() != 3 ||
            bool(sidebarCopy.Radar()) != (step == 32)) {
            const auto& f = reinterpret_cast<const SHPFile*>(anim)->Frames[index];
            std::fprintf(stderr, "%d,%d %dx%d flags%d pending%d source%d header%d\n", f.Left, f.Top,
                f.Width, f.Height, f.Flags, int(sidebarCopy.pending), int(bool(sidebarPips)),
                int(sidebarPips && sidebarPips->header));
            return false;
        }
        std::vector<SpriteRasterCommand> commands;
        std::vector<SpriteRasterRow> rows;
        std::vector<unsigned> bytes, tables;
        sidebarCopy.pass->Publish(sidebarCopy.shift, commands, rows, bytes, tables);
        SpriteLockScope lock(visible.get(), sidebar.get());
        if (!Read(*visible, base)) return false;
        for (unsigned packed : base) if ((packed & 65535u) != Sidebar) {
            std::fprintf(stderr, "prepainted\n");
            return false;
        }
        return Compare(device, context, raster,
            {w, h, base, {}, commands, rows, bytes, tables, {}, {}, sidebarCopy.Radar()}, expected);
    };
    bool ok = cold();
    for (int step = 0; ok && step <= 64; ++step) {
        ok = check(step);
        if (!ok) std::fprintf(stderr, "Radar side %d, activation cycle step %d failed.\n", side, step);
    }
    if (ok && sidebarPips && sidebarPips->animation) {
        // A partial source write must preserve the separate button strip
        // and the visible copy of the animation.
        const auto dirty = sidebarPips->animation->bounds;
        Resolve_Sidebar_Area(dirty);
        ok = sidebarPips && sidebarPips->header && !sidebarPips->animation &&
            sidebarCopy.pass && sidebarCopy.pass->header && sidebarCopy.pass->animation;
    } else ok = false;
    Hide_Sidebar_Hud();
    ok = ok && !sidebarPips && !sidebarCopy.pass &&
        Read(*sidebar, base) && base == expected && Read(*visible, base) && base == expected;
    radarCapture.Reset();
    batch.frameActive = false;
    SidebarSurface = nullptr;
    SidebarDrawer = nullptr;
    Forget_Sprite_Surface(visible.get());
    VisibleSurface = nullptr;
    DepthBuffer = nullptr;
    AlphaBuffer = nullptr;
    return ok;
}

bool Check_Radar_Panels(ID3D11Device& device, ID3D11DeviceContext& context,
    Dx11SpriteRaster& raster, const std::string& dir)
{
    CD::Override_Swap(true);
    RAMFileClass keys(const_cast<char*>(Keys), static_cast<int>(std::strlen(Keys)));
    INIClass ini;
    ini.Load(keys);
    const auto key = ini.Get_PKey(true);
    MixFileClass md((dir + "/RA2MD.MIX").c_str(), &key), base((dir + "/RA2.MIX").c_str(), &key);
    const auto load = [](const char* name) {
        CCFileClass file(name);
        std::vector<unsigned char> data;
        if (file.Is_Available() && file.Size() > 0) {
            const int size = file.Size();
            data.resize(size);
            if (file.Read(data.data(), size) != size) data.clear();
        }
        if (data.empty()) std::fprintf(stderr, "Unable to load %s.\n", name);
        return data;
    };
    for (int side = 0; side < 3; ++side) {
        MixFileClass sideMD(side ? "SIDEC02MD.MIX" : "SIDEC01MD.MIX", &key);
        MixFileClass sideBase(side ? "SIDEC02.MIX" : "SIDEC01.MIX", &key);
        const auto ui = load("SIDEBAR.PAL"), pal = load(side == 2 ? "RADARYURI.PAL" : "SIDEBAR.PAL");
        const auto top = load("TOP.SHP"), anim = load(side == 2 ? "RADARY.SHP" : "RADAR.SHP");
        const auto first = load("DIPLOBTN.SHP"), second = load("OPTBTN.SHP");
        if (ui.size() != 768 || pal.size() != 768 || top.empty() || anim.empty() ||
            first.empty() || second.empty()) return false;
        PaletteClass header, animation;
        for (int i = 0; i < 256; ++i) {
            header[i] = RGBClass(ui[3*i] << 2, ui[3*i+1] << 2, ui[3*i+2] << 2);
            animation[i] = RGBClass(pal[3*i] << 2, pal[3*i+1] << 2, pal[3*i+2] << 2);
        }
        const auto shape = [](const auto& data) { return reinterpret_cast<const ShapeSet*>(data.data()); };
        if (!Check_Radar_Sequence(device, context, raster, side, header, animation,
                shape(top), shape(anim), shape(first), shape(second))) return false;
        std::printf("PASS side %d original TOP, DIPLOBTN, OPTBTN and %s.SHP 0-32-0, partial copies, map and replay.\n",
            side, side == 2 ? "RADARY" : "RADAR");
    }
    return true;
}
