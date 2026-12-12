// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "display/menu_paint.h"
#include "game/ares_ui_colors.h"
#include "surface.h"
#include "srfcache.h"

namespace YR::Display {

// Borrowed for one paint. Read the Win32 composition once, then pass the
// same text, scroll and caret state to either rendering path.
struct MenuComposition {
    const wchar_t* text{};
    int length{}, cursor{}, composing{};
};

void Draw_Menu_Edit_Run(Surface* surface, Rect* area, wchar_t* text, int caret, BitFont* font,
    unsigned color, int* scroll, int focused, int password, int frame, int extra, MenuComposition composition);

inline RECT Menu_Rect(const Rect& r)
{
    return {r.X, r.Y, r.X + r.Width, r.Y + r.Height};
}

inline void Menu_Image(MenuPaint& paint, RECT dst, Surface* source, bool tile = false,
    SIZE size = {}, POINT start = {}, int tint = -1, unsigned tintColor = 0, unsigned key = 0x10000)
{
    if (!source || source->Bytes_Per_Pixel() != 2) {
        paint.failed = true;
        return;
    }
    if (!size.cx && !size.cy) size = {source->Get_Width(), source->Get_Height()};
    if (start.x < 0 || start.y < 0 || size.cx <= 0 || size.cy <= 0
        || start.x > source->Get_Width() - size.cx || start.y > source->Get_Height() - size.cy) {
        paint.failed = true;
        return;
    }
    const auto* pixels = source->Lock(Point2D(start.x, start.y));
    if (!pixels) {
        paint.failed = true;
        return;
    }
    struct Unlock { Surface* source; ~Unlock() { source->Unlock(); } } guard{source};
    paint.Image(dst, size, pixels, source->Stride(), tile, key, tint, tintColor);
}

inline void Menu_Bevel(MenuPaint& paint, RECT outer, unsigned gapLeft = 0, unsigned gapRight = 0)
{
    const unsigned light = OwnerDraw::BevelLightColor;
    const unsigned shadow = OwnerDraw::BevelShadowColor;
    const unsigned middle = (light & shadow) + (((light ^ shadow) & 0xfefefe) >> 1);
    paint.Border(outer, ODColorToHiColor(light), ODColorToHiColor(shadow),
        ODColorToHiColor(middle), gapLeft, gapRight);
}

inline void Menu_Arrow(MenuPaint& paint, POINT origin, bool up, bool pressed, bool dark, int alpha = -1)
{
    const char* name = up ? (pressed ? "guparrowp.pcx" : "guparrowr.pcx")
                          : (pressed ? "gdnarrowp.pcx" : "gdnarrowr.pcx");
    if (auto* arrow = SurfaceCache.GetSurface(name + !dark)) {
        Menu_Image(paint, {origin.x, origin.y, origin.x + arrow->Get_Width(), origin.y + arrow->Get_Height()},
            arrow, false, {}, {}, alpha);
    }
}

inline void Menu_Scroll(MenuPaint& paint, RECT rect, Surface* parent, POINT start, Surface* cache,
    int alpha, int top, int bottom, bool dark, bool up, bool down)
{
    const LONG width = rect.right - rect.left, height = rect.bottom - rect.top;
    auto* middle = SurfaceCache.GetSurface(dark ? "gsbgripm.pcx" : "sbgripm.pcx");
    auto* first = SurfaceCache.GetSurface(dark ? "gsbgript.pcx" : "sbgript.pcx");
    auto* last = SurfaceCache.GetSurface(dark ? "gsbgripb.pcx" : "sbgripb.pcx");
    if (!middle || !first || !last || height < 44 || width <= 0 || bottom <= top) {
        paint.failed = true;
        return;
    }
    Menu_Image(paint, rect, parent, false, {width, height}, start);
    Menu_Bevel(paint, {rect.left - 2, rect.top - 2, rect.right + 2, rect.bottom + 2});
    Menu_Image(paint, {rect.left, rect.top + top, rect.left + middle->Get_Width(),
        rect.top + bottom}, middle, true);
    auto cap = [&](Surface* image, LONG y) {
        Menu_Image(paint, {rect.left, y, rect.right, y + first->Get_Height()}, image);
        if (paint.failed) return;
        // ScrollBarHandler transposes the middle PCX dimensions for BOTH
        // source rectangles. Clip against actual cap pixels after scaling.
        auto& quad = paint.quads.back();
        quad.mode = 5;
        quad.first = unsigned(middle->Get_Height()) | (unsigned(middle->Get_Width()) << 16);
    };
    cap(first, rect.top + top);
    cap(last, rect.top + bottom - last->Get_Height());
    auto button = [&](LONG y, bool upward, bool pressed) {
        const POINT from = cache ? POINT{0, y} : POINT{start.x, start.y + y};
        Menu_Image(paint, {rect.left, rect.top + y, rect.right, rect.top + y + 22},
            cache ? cache : parent, false, {width, 22}, from, cache ? -1 : alpha, 0xffff);
        if (paint.failed) return;
        auto& quad = paint.quads.back();
        quad.mode = 6;
        quad.key = OwnerDraw::ScrollButtonBevelAlpha | (pressed ? 256u : 0u);
        Menu_Arrow(paint, {rect.left, rect.top + y}, upward, pressed, dark);
    };
    button(0, true, up);
    button(height - 22, false, down);
}

inline void Menu_Tooltip(MenuPaint& paint, const Rect& bounds, unsigned color, const wchar_t* text, Surface* surface)
{
    if (bounds.Width < 8 || bounds.Height < 4) {
        paint.failed = true;
        return;
    }
    const RECT r = Menu_Rect(bounds);
    const unsigned dark = (color >> 1) & 0x7befu;
    paint.Fill(r, dark);
    paint.Fill({r.left + 8, r.top + 4, r.right, r.bottom}, color);
    OwnerDraw::PrintTextFixedLength(OwnerDraw::PrimaryTextColor, nullptr, bounds, text, int(wcslen(text)),
        1, 1, surface, 0);
    const unsigned border = ODColorToHiColor(OwnerDraw::DefaultBorderColor);
    paint.Fill({r.left, r.top, r.right, r.top + 1}, border);
    paint.Fill({r.left, r.bottom - 1, r.right, r.bottom}, border);
    paint.Fill({r.left, r.top + 1, r.left + 1, r.bottom - 1}, border);
    paint.Fill({r.right - 1, r.top + 1, r.right, r.bottom - 1}, border);
}

// Keep COLORREF until the same conversion used by the software painter.
// Disabled radio text keeps its own color under the whole-button tint.
inline int Menu_Checkbox_Color(bool disabled) noexcept
{
    const auto& colors = AresUI::DialogColors;
    return disabled ? colors.CheckboxDisabled : colors.Checkbox;
}

inline int Menu_Slider_Color(bool disabled) noexcept
{
    const auto& colors = AresUI::DialogColors;
    return disabled ? colors.SliderDisabled : colors.Slider;
}

inline int Menu_Button_Color(bool radio, bool disabled) noexcept
{
    const auto& colors = AresUI::DialogColors;
    if (radio) return colors.Radio;
    return disabled && colors.ButtonDisabled >= 0 ? colors.ButtonDisabled : colors.Button;
}

inline void Menu_Button(MenuPaint& paint, RECT rect, Surface* background, Surface* custom,
    const wchar_t* text, BitFont* font, Surface* target, bool pressed, bool disabled, bool radio)
{
    const LONG width = rect.right - rect.left, height = rect.bottom - rect.top;
    if (disabled) {
        paint.dim = rect;
        paint.alpha = 128;
    }
    if (custom) {
        Menu_Image(paint, rect, custom, false, {width, height});
        return;
    }
    if (width < 17 || !background) {
        paint.failed = true;
        return;
    }
    const bool down = pressed && !disabled;
    const bool large = height >= 30;
    const int h = large ? 30 : 24;
    const LONG y = rect.top + (height - h) / 2 + (pressed ? 2 : 0);
    auto* left = SurfaceCache.GetSurface(large ? (down ? "bde_li30.pcx" : "bue_li30.pcx")
                                               : (down ? "bde_li24.pcx" : "bue_li24.pcx"));
    auto* mid = SurfaceCache.GetSurface(large ? (down ? "bde_mi30.pcx" : "bue_mi30.pcx")
                                              : (down ? "bde_mi24.pcx" : "bue_mi24.pcx"));
    auto* right = SurfaceCache.GetSurface(large ? (down ? "bde_ri30.pcx" : "bue_ri30.pcx")
                                                : (down ? "bde_ri24.pcx" : "bue_ri24.pcx"));
    if (!left || !mid || !right) {
        paint.failed = true;
        return;
    }
    Menu_Image(paint, {rect.left, rect.top, rect.left + background->Get_Width(),
        rect.top + background->Get_Height()}, background);
    // Stock "24" pieces are only 20 pixels high and the right cap is
    // eight pixels wide. Equal-size Blit_From clips both source and target.
    const int lw = (std::min)(7, left->Get_Width());
    const int lh = (std::min)(h, left->Get_Height());
    const int rw = (std::min)(10, right->Get_Width());
    Menu_Image(paint, {rect.left, y, rect.left + lw, y + lh}, left, false, {lw, lh});
    Menu_Image(paint, {rect.left + 7, y, rect.right - 3, y + mid->Get_Height()}, mid, true);
    Menu_Image(paint, {rect.right - 10, y, rect.right - 10 + rw, y + right->Get_Height()}, right, false,
        {rw, right->Get_Height()});
    if (text && font) {
        LTRBStruct clip{int(rect.left) + (pressed ? 2 : 0), int(y) + (pressed ? 5 : 1),
            int(rect.right) - 2, int(y) + left->Get_Height() - (radio ? 2 : 0)};
        OwnerDraw::DrawWideText(target, text, &clip, font, Menu_Button_Color(radio, disabled), 5, 12, 0, 0, 0);
    }
}

} // namespace YR::Display
