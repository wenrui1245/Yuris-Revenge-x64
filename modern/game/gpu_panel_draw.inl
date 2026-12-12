// SPDX-License-Identifier: GPL-3.0-or-later
// Included by gpu_sprite_batch.cpp inside YR::Display, alongside the retained HUD.

static bool Queue_Panel_Draw(Surface& target, const HudShapeDraw& draw)
{
    auto* scope = SidebarPanelScope::current;
    if (!scope || &target != SidebarSurface || target.Is_Direct_Draw() ||
        DSurface::Get_Primary_Color_Mode() != COLORMODE_565) return false;
    if (sidebarPips && sidebarPips->target != &target) return false;
    // Independent overlays publish last. Resolve an older overlapping one
    // before inserting art at its location.
    if (sidebarPips && ((sidebarPips->shapes && sidebarPips->shapes->Hits_Controls(draw.dest)) ||
        (sidebarPips->Radar_Bounds().Is_Valid() && draw.dest.Is_Overlapping(sidebarPips->Radar_Bounds()))))
        Resolve_Sidebar_Area(draw.dest);
    if (!sidebarPips) sidebarPips.emplace().target = &target;
    auto& pass = *sidebarPips;
    auto& panels = pass.panels;
    try {
        if (!panels) panels = std::make_shared<SidebarPanels>();
        else if (panels.use_count() != 1) {
            panels = std::make_shared<SidebarPanels>(*panels);
            panels->Compact();
        }
        if (scope->started && !panels->runs.empty() && panels->runs.back() &&
            panels->runs.back()->part == scope->part && panels->runs.back().use_count() == 1) {
            if (!panels->runs.back()->Append(draw)) return false;
        } else {
            if (panels->runs.size() >= SidebarPanels::Limit) panels->Compact();
            // A custom transparent skin may keep depending on the old pixels.
            // Bound that history by resolving the oldest dependency.
            if (panels->runs.size() >= SidebarPanels::Limit) {
                Resolve_Panels(panels->runs.front()->bounds);
                if (!sidebarPips || !panels || panels->runs.size() >= SidebarPanels::Limit) return false;
            }
            auto run = std::make_shared<SidebarHudShapes>();
            run->part = scope->part;
            if (!run->Append(draw)) return false;
            auto& last = panels->latest[scope->part];
            panels->runs.push_back(std::move(run));
            if (last && panels->runs.back()->Covers(panels->runs[last - 1]->bounds))
                panels->runs[last - 1].reset();
            last = static_cast<unsigned>(panels->runs.size());
            scope->started = true;
        }
        panels->bounds = Hud_Union(panels->bounds, draw.dest);
        pass.Update_Bounds();
        sidebarHudUsed = true;
        return true;
    } catch (const std::bad_alloc&) {
        if (!pass.bounds.Is_Valid()) sidebarPips.reset();
        return false;
    }
}

// The command bar is drawn between tactical background and foreground.
// Keep scene order without testing or writing world depth.
static bool Queue_Bar_Art(Surface& target, const HudShapeDraw& art)
{
    if (art.sourceStride && art.mode != SceneRasterMode::IndexedSprite) return false;
    if (&target != CompositeSurface || target.Is_Locked() || target.Is_Direct_Draw() ||
        !DepthBuffer || !AlphaBuffer) return false;
    SpriteBatchScope scope(&target);
    SpriteCaptureGuard capture(target, true);
    if (!capture) return false;
    const auto& area = art.dest;
    const auto& z = DepthBuffer->Get_Bounds();
    const auto& a = AlphaBuffer->Get_Bounds();
    if (!Contains({0, z.Y, z.Width, z.Height}, area) || !Contains({0, a.Y, a.Width, a.Height}, area)) return false;
    static constexpr unsigned short unlit[256] = {};
    SpriteDraw draw{};
    draw.dest = &target;
    draw.x = area.X;
    draw.y = area.Y;
    draw.width = area.Width;
    draw.height = area.Height;
    draw.encoded = art.pixels;
    draw.indexStride = art.sourceStride;
    draw.leadSkip = art.leadSkip;
    // RLE has only a length prefix per row, no random-access row index.
    for (int i = 0; i < art.topSkip; ++i) {
        const int size = draw.encoded[0] | (draw.encoded[1] << 8);
        if (size < 3) return false;
        draw.encoded += size;
    }
    draw.mode = art.mode;
    draw.tint = static_cast<unsigned short>(art.tint);
    draw.baseZ = -1;
    draw.zStepNumerator = 1;
    draw.shadeTable = unlit;
    draw.palette = art.palette;
    draw.paletteSize = 256;
    draw.destPixels = static_cast<unsigned short*>(target.Lock(area.Top_Left()));
    if (!draw.destPixels) return false;
    draw.pitch = target.Stride();
    draw.depth = reinterpret_cast<unsigned short*>(DepthBuffer->Get_Buffer_Offset({area.X, area.Y - z.Y}));
    draw.depthStride = DepthBuffer->Get_Buffer_Width();
    draw.alpha = reinterpret_cast<unsigned short*>(Shroud_Offset(*AlphaBuffer, {area.X, area.Y - a.Y},
        area.Width, area.Height, true));
    draw.alphaStride = AlphaBuffer->Get_Buffer_Width();
    const bool queued = Try_Queue_Sprite(draw);
    target.Unlock();
    return queued;
}

bool Try_Queue_Panel_Art(Surface& target, ConvertClass& convert, const ShapeSet* shape, int frame,
    const Point2D& point, const Rect& window, ShapeFlags_Type flags)
{
    if (!SidebarPanelScope::current || !batch.frameActive || !Sprites_Enabled()) return false;
    const bool bar = SidebarPanelScope::current->part == SidebarPanelScope::CommandBar;
    if (!bar && !Can_Queue_Sidebar(target)) return false;
    const auto draw = Describe_Hud_Shape(target, convert, shape, frame, point, window, flags);
    return draw && (bar ? Queue_Bar_Art(target, *draw) : Queue_Panel_Draw(target, *draw));
}

bool Try_Queue_Cameo_Backdrop(Surface& target, Rect box)
{
    if (!Can_Queue_Sidebar(target) || target.Bytes_Per_Pixel() != 2) return false;
    box = Intersect(target.Get_Rect(), box);
    return !box.Is_Valid() || Queue_Panel_Draw(target,
        {box, nullptr, nullptr, 0, 0, 0, SceneRasterMode::HudShade, 255u - 0xafu});
}

bool Try_Queue_Panel_Image(Surface& target, const Surface& image, Rect dest, bool transparent)
{
    if (!SidebarPanelScope::current || !Can_Queue_Sidebar(target) || &target == &image ||
        image.Bytes_Per_Pixel() != 2 || image.Is_Direct_Draw() || target.Bytes_Per_Pixel() != 2 ||
        dest.Width != image.Get_Width() || dest.Height != image.Get_Height()) return false;
    auto src = image.Get_Rect();
    if (!XSurface::Clip_Software_Copy(dest, target.Get_Rect(), target.Get_Rect(), src, image.Get_Rect(),
        image.Get_Rect())) return false;
    const auto* pixels = static_cast<const unsigned char*>(image.Lock(src.Top_Left()));
    if (!pixels) return false;
    const bool queued = Queue_Panel_Draw(target, {dest, pixels, nullptr, image.Stride(), 0, 0,
        SceneRasterMode::HudImage, transparent ? 1u : 0u});
    image.Unlock();
    return queued;
}
