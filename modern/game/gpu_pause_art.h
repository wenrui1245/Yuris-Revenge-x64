// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "game/gpu_page_art.h"
#include "draw.h"
#include "resource_ids.h"
#include "windlg.h"

namespace YR::Display {

inline bool Pause_Dialog(int id)
{
    return id == IDD_OPT_CTRL_SP || id == IDD_OPT_CTRL_MP || id == IDD_MISSION_ABORT
        || id == IDD_MISSION_LOAD || id == IDD_MISSION_SAVE || id == IDD_MISSION_DELETE;
}

inline bool Confirmation_Dialog(int id)
{
    return id == IDD_MSGBOX_1 || id == IDD_MSGBOX_3 || id == IDD_MSGBOX_3_SMALL
        || id == 252 || id == 269 || id == 288 || id == 289 || id == 294;
}

inline void Add_Pause_Control(PauseControls& bounds, int id, RECT rect)
{
    InflateRect(&rect, 8, 8); // border, focus and text shadow
    UnionRect(&bounds, &bounds, &rect);
    // Keep the description separate on Save. Load and Delete have no
    // edit field, so the list itself forms their lower band.
    const bool upper = id == IDC_MSGBOX_TEXT || id == 1036 || id == IDC_MISSION_SAVE_LIST || id == -1;
    auto& band = upper ? bounds.upper : bounds.lower;
    UnionRect(&band, &band, &rect);
}

inline bool Include_Pause_Control(HWND dialog, int id, PauseControls& bounds)
{
    RECT rect{};
    if (!Get_Display_Rect(GetDlgItem(dialog, id), &rect) || IsRectEmpty(&rect)) return false;
    Add_Pause_Control(bounds, id, rect);
    return true;
}

struct PauseBands { RECT upper, lower; };

inline PauseBands Pause_Bands(const PauseControls& controls)
{
    PauseBands bands{};
    // Keep a single backing patch for overlapping, reordered or clipped
    // controls. The same decision applies to the GPU mask and modal restore.
    if (!IntersectRect(&bands.upper, &controls, &controls.upper)
        || !IntersectRect(&bands.lower, &controls, &controls.lower)
        || bands.upper.bottom >= bands.lower.top) return {controls, {}};
    return bands;
}

inline bool Pause_Control_Area(HWND dialog, int type, PauseControls& controls)
{
    // Only controls in the playfield need a hole. Side buttons and the
    // help line occupy separate artwork outside the background rectangle.
    if (type == IDD_OPT_CTRL_SP || type == IDD_OPT_CTRL_MP) return true;
    if (type == IDD_MISSION_ABORT) return Include_Pause_Control(dialog, -1, controls);
    const int list = type == IDD_MISSION_LOAD ? IDC_MISSION_LOAD_LIST :
        type == IDD_MISSION_SAVE ? IDC_MISSION_SAVE_LIST : IDC_MISSION_DELETE_LIST;
    return Include_Pause_Control(dialog, 1036, controls) && Include_Pause_Control(dialog, list, controls)
        && (type != IDD_MISSION_SAVE || Include_Pause_Control(dialog, IDC_MISSION_SAVE_DESC, controls));
}

inline Rect Pause_Rect(RECT r) { return {r.left, r.top, r.right - r.left, r.bottom - r.top}; }

// A custom layout that overlaps a caption, prompt or button stays in software.
inline bool Reserve_Pause_Radar(PauseRegion& region, const Rect& at, const SHPStruct& image,
    int width, const RECT& title, const RECT& button, bool untitled = false)
{
    if (at.X != region.bounds.right || at.X + at.Width != width
        || at.Y < region.bounds.top || at.Y + at.Height > region.bounds.bottom
        || image.Flags == -1 || image.Get_Count() <= 0 || at.Width != image.Get_Width()
        || at.Height != image.Get_Height() || region.controls.right > at.X
        || (untitled ? !IsRectEmpty(&title) : IsRectEmpty(&title) || title.bottom + 8 > at.Y)
        || IsRectEmpty(&button) || button.top - 8 < at.Y + at.Height) return false;
    const auto frame = image.GetFrameBounds(0);
    if (frame.X < 0 || frame.Y < 0 || !frame.Is_Valid()
        || frame.X + frame.Width > at.Width || frame.Y + frame.Height > at.Height) return false;
    region.radar = {at.X, at.Y, width, at.Y + at.Height};
    region.bounds.right = width;
    return true;
}

// Only an aligned, uncompressed index plane can be sliced by row.
inline bool Pause_Strip_Frame(const RECT& radar, const Rect& at, const SHPStruct& image)
{
    if (IsRectEmpty(&radar) || at.X != radar.left || at.Y < 0 || !at.Is_Valid()
        || at.Width != radar.right - radar.left || image.Flags == -1 || image.Get_Count() <= 0
        || image.HasCompression(0) || image.Get_Width() != at.Width || image.Get_Height() != at.Height) return false;
    const auto frame = image.GetFrameBounds(0);
    return !frame.X && !frame.Y && frame.Width == at.Width && frame.Height == at.Height;
}

inline int Pause_Top_Rows(const RECT& radar, const RECT& title, const Rect& at, const SHPStruct& image,
    bool untitled = false)
{
    if (at.Y + at.Height != radar.top || !Pause_Strip_Frame(radar, at, image)) return 0;
    if (IsRectEmpty(&title)) return untitled ? at.Height : 0;
    const int first = (std::max)(at.Y, int(title.bottom) + 8);
    return (std::max)(0, int(radar.top) - first);
}

inline int Pause_Bottom_Rows(const PauseRegion& region, const RECT& button, const Rect& at,
    const SHPStruct& image)
{
    if (IsRectEmpty(&button) || at.Y != region.radar.bottom || !Pause_Strip_Frame(region.radar, at, image)) return 0;
    const int end = (std::min)(button.top - 8, region.bounds.bottom);
    return (std::clamp)(end - at.Y, 0, at.Height);
}

inline bool Record_Pause_Strip(PageCommands& list, ConvertClass& colors, const SHPStruct& image,
    const RECT& radar, int y, int rows, int skip)
{
    const int width = radar.right - radar.left;
    if (colors.Bytes_Per_Pixel() != 2 || rows <= 0 || skip < 0 || skip + rows > image.Get_Height()
        || width != image.Get_Width()) return false;
    const auto* pixels = image.GetPixels(0);
    if (!pixels) return false;
    colors.Set_Remap(nullptr);
    return list.Shape(radar.left, y, width, rows, radar.right, y + rows,
        pixels + skip * width, false, colors.Get_Translate_Table());
}

inline bool Record_Pause_Art(PageCommands& list, const PauseRegion& region, ConvertClass& colors,
    SHPStruct* shape, bool popup)
{
    auto rect = Pause_Rect(region.bounds);
    if (!IsRectEmpty(&region.radar)) rect.Width = region.radar.left - rect.X;
    if (!popup) Page_Box(list, rect, 0);
    if (!Page_Shape(list, colors, shape, {rect.X, rect.Y}, rect)) return false;
    // A hole exposes the list, edit or prompt, including the original backing
    // surface needed by focus changes. RGB565 black must stay opaque.
    const auto bands = Pause_Bands(region.controls);
    Page_Box(list, Pause_Rect(bands.upper), 65536);
    Page_Box(list, Pause_Rect(bands.lower), 65536);
    return true;
}

// Draw_Shape uses window-relative coordinates even for a partial clip.
// 'origin' and 'clip' are in screen space, 'target' can be a popup-local cache.
inline void Pause_Patch(Surface& dest, ConvertClass& colors, SHPStruct* shape, POINT origin,
    POINT target, RECT clip)
{
    if (IsRectEmpty(&clip)) return;
    const Point2D at(origin.x - clip.left, origin.y - clip.top);
    OffsetRect(&clip, -target.x, -target.y);
    Draw_Shape(dest, colors, reinterpret_cast<const ShapeSet*>(shape), 0, at, Pause_Rect(clip), SHAPE_WIN_REL);
}

inline void Pause_Patch(Surface& dest, ConvertClass& colors, SHPStruct* shape, POINT origin,
    POINT target, const PauseControls& controls)
{
    const auto bands = Pause_Bands(controls);
    Pause_Patch(dest, colors, shape, origin, target, bands.upper);
    Pause_Patch(dest, colors, shape, origin, target, bands.lower);
}

inline void Pause_Title_Base(Surface& dest, ConvertClass& colors, SHPStruct* image,
    const Rect& at, int retainedRows)
{
    Pause_Patch(dest, colors, image, {at.X, at.Y}, {},
        {at.X, at.Y, at.X + at.Width, at.Y + at.Height - retainedRows});
}

inline void Pause_Button_Base(Surface& dest, ConvertClass& colors, SHPStruct* image,
    const Rect& at, int retainedRows)
{
    Pause_Patch(dest, colors, image, {at.X, at.Y}, {},
        {at.X, at.Y + retainedRows, at.X + at.Width, at.Y + at.Height});
}

inline void Pause_Modal_Strip(Surface& dest, ConvertClass& colors, SHPStruct* image,
    const RECT& radar, int y, int rows, int skip, RECT popup)
{
    const RECT strip{radar.left, y, radar.right, y + rows};
    RECT part{};
    if (IntersectRect(&part, &strip, &popup))
        Pause_Patch(dest, colors, image, {radar.left, y - skip}, {popup.left, popup.top}, part);
}

// Borrow these resources only while painting. Device recreation uses the
// indexed rows copied into PageCommands, never this view of the MIX data.
struct PauseRadarArt {
    ConvertClass* side;
    SHPStruct *credits, *top;
    ConvertClass* radarColors;
    SHPStruct *radar, *bottom;

    void Trim(PauseRegion& region, const RECT& title, const RECT& button, bool untitled,
        const Rect& heading, const Rect& above, const Rect& below) const
    {
        region.credits = false;
        region.radarTopRows = region.radarBottomRows = 0;
        if (!side) return;
        if (top) {
            region.radarTopRows = Pause_Top_Rows(region.radar, title, above, *top, untitled);
            region.credits = untitled && region.radarTopRows > 0 && region.radarTopRows == above.Height && credits
                && heading.Y == 0 && heading.Height == above.Y && Pause_Strip_Frame(region.radar, heading, *credits);
        }
        if (bottom) region.radarBottomRows = Pause_Bottom_Rows(region, button, below, *bottom);
    }

    bool Record(PageCommands& list, const PauseRegion& region) const
    {
        const auto& r = region.radar;
        const int upper = region.radarTopRows, lower = region.radarBottomRows;
        const Rect rect = Pause_Rect(r);
        if (!radar || !radarColors || !rect.Is_Valid()) return false;
        if (region.credits && (!side || !credits
            || !Record_Pause_Strip(list, *side, *credits, r, 0, credits->Get_Height(), 0))) return false;
        if (upper && (!side || !top || !Record_Pause_Strip(list, *side, *top, r, r.top - upper, upper,
            top->Get_Height() - upper))) return false;
        if (!Page_Shape(list, *radarColors, radar, rect.Top_Left(), rect)) return false;
        return !lower || (side && bottom && Record_Pause_Strip(list, *side, *bottom, r, r.bottom, lower, 0));
    }

    void Restore(Surface& dest, const PauseRegion& region, RECT popup) const
    {
        const auto& r = region.radar;
        if (IsRectEmpty(&r) || popup.right <= r.left || popup.left >= r.right) return;
        const int upper = region.radarTopRows, lower = region.radarBottomRows;
        if (region.credits && side && credits)
            Pause_Modal_Strip(dest, *side, credits, r, 0, credits->Get_Height(), 0, popup);
        if (upper && side && top)
            Pause_Modal_Strip(dest, *side, top, r, r.top - upper, upper, top->Get_Height() - upper, popup);
        if (radar && radarColors)
            Pause_Modal_Strip(dest, *radarColors, radar, r, r.top, r.bottom - r.top, 0, popup);
        if (lower && side && bottom)
            Pause_Modal_Strip(dest, *side, bottom, r, r.bottom, lower, 0, popup);
    }
};

inline void Pause_Modal_Band(Surface& dest, ConvertClass& colors, SHPStruct* shape,
    POINT target, RECT part, const RECT& controls)
{
    RECT hole{};
    if (!IntersectRect(&hole, &part, &controls)) {
        Pause_Patch(dest, colors, shape, {}, target, part);
        return;
    }
    Pause_Patch(dest, colors, shape, {}, target, {part.left, part.top, part.right, hole.top});
    Pause_Patch(dest, colors, shape, {}, target, {part.left, hole.top, hole.left, hole.bottom});
    Pause_Patch(dest, colors, shape, {}, target, {hole.right, hole.top, part.right, hole.bottom});
    Pause_Patch(dest, colors, shape, {}, target, {part.left, hole.bottom, part.right, part.bottom});
}

// Restore only the missing background beneath a modal. Each half contains
// at most one control band, including when the popup starts in the gap.
inline void Pause_Modal_Base(Surface& dest, ConvertClass& colors, SHPStruct* shape,
    const PauseRegion& region, RECT popup)
{
    RECT part{};
    if (!IntersectRect(&part, &region.bounds, &popup)) return;
    // The separate side shapes restore their own footprint.
    if (!IsRectEmpty(&region.radar)) {
        part.right = (std::min)(part.right, region.radar.left);
        if (part.left >= part.right) return;
    }
    const POINT target{popup.left, popup.top};
    const auto bands = Pause_Bands(region.controls);
    if (!IsRectEmpty(&bands.lower) && part.bottom > bands.lower.top) {
        RECT lower = part;
        lower.top = (std::max)(part.top, bands.lower.top);
        Pause_Modal_Band(dest, colors, shape, target, lower, bands.lower);
        part.bottom = lower.top;
    }
    if (part.top < part.bottom) Pause_Modal_Band(dest, colors, shape, target, part, bands.upper);
}

void Restore_Pause_Modal_Base(Surface& surface, RECT area);

} // namespace YR::Display
