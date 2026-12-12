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

inline bool Include_Pause_Control(HWND dialog, int id, RECT& bounds)
{
    RECT rect{};
    if (!Get_Display_Rect(GetDlgItem(dialog, id), &rect) || IsRectEmpty(&rect)) return false;
    InflateRect(&rect, 8, 8); // border, focus and text shadow
    UnionRect(&bounds, &bounds, &rect);
    return true;
}

inline bool Pause_Control_Area(HWND dialog, int type, RECT& controls)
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

// Keep the right strip transparent except for the static radar frame.
// A custom layout that overlaps a caption or a button stays in software.
inline bool Reserve_Pause_Radar(PauseRegion& region, const Rect& at, const SHPStruct& image,
    int width, const RECT& title, const RECT& button)
{
    if (at.X != region.bounds.right || at.X + at.Width != width
        || at.Y < region.bounds.top || at.Y + at.Height > region.bounds.bottom
        || image.Flags == -1 || !image.Get_Count() || at.Width != image.Get_Width()
        || at.Height != image.Get_Height() || IsRectEmpty(&title) || IsRectEmpty(&button)
        || title.bottom + 8 > at.Y || button.top - 8 < at.Y + at.Height) return false;
    const auto frame = image.GetFrameBounds(0);
    if (frame.X < 0 || frame.Y < 0 || !frame.Is_Valid()
        || frame.X + frame.Width > at.Width || frame.Y + frame.Height > at.Height) return false;
    region.radar = {at.X, at.Y, width, at.Y + at.Height};
    region.bounds.right = width;
    return true;
}

// A title can straddle CREDITS.SHP and TOP.SHP. Keep its background
// and shadow in software. Only a raw, aligned frame can be sliced directly.
inline int Pause_Top_Rows(const RECT& radar, const RECT& title, const Rect& at, const SHPStruct& image)
{
    if (IsRectEmpty(&radar) || IsRectEmpty(&title) || at.X != radar.left || at.Y < 0
        || at.Y + at.Height != radar.top || at.Width != radar.right - radar.left
        || image.Flags == -1 || !image.Get_Count() || image.HasCompression(0)
        || image.Get_Width() != at.Width || image.Get_Height() != at.Height) return 0;
    const auto frame = image.GetFrameBounds(0);
    if (frame.X || frame.Y || frame.Width != at.Width || frame.Height != at.Height) return 0;
    const int first = (std::max)(at.Y, int(title.bottom) + 8);
    return (std::max)(0, int(radar.top) - first);
}

inline bool Record_Pause_Top(PageCommands& list, const PauseRegion& region,
    ConvertClass& colors, const SHPStruct& image)
{
    const auto& r = region.radar;
    const int width = r.right - r.left, rows = region.radarTopRows;
    const auto* pixels = image.GetPixels(0);
    if (!pixels || colors.Bytes_Per_Pixel() != 2 || rows <= 0 || rows > image.Get_Height()) return false;
    colors.Set_Remap(nullptr);
    return list.Shape(r.left, r.top - rows, width, rows, r.right, r.top,
        pixels + (image.Get_Height() - rows) * width, false, colors.Get_Translate_Table());
}

inline bool Record_Pause_Radar(PageCommands& list, const PauseRegion& region, ConvertClass& colors,
    SHPStruct* image)
{
    const auto rect = Pause_Rect(region.radar);
    return image && rect.Is_Valid() && Page_Shape(list, colors, image, rect.Top_Left(), rect);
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
    Page_Box(list, Pause_Rect(region.controls), 65536);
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

inline void Pause_Title_Base(Surface& dest, ConvertClass& colors, SHPStruct* image,
    const Rect& at, int retainedRows)
{
    Pause_Patch(dest, colors, image, {at.X, at.Y}, {},
        {at.X, at.Y, at.X + at.Width, at.Y + at.Height - retainedRows});
}

inline void Pause_Modal_Top(Surface& dest, ConvertClass& colors, SHPStruct* image,
    const PauseRegion& region, RECT popup)
{
    const auto& r = region.radar;
    const RECT top{r.left, r.top - region.radarTopRows, r.right, r.top};
    RECT part{};
    if (IntersectRect(&part, &top, &popup))
        Pause_Patch(dest, colors, image, {r.left, r.top - image->Get_Height()}, {popup.left, popup.top}, part);
}

inline void Pause_Modal_Radar(Surface& dest, ConvertClass& colors, SHPStruct* image,
    const PauseRegion& region, RECT popup)
{
    RECT part{};
    if (IntersectRect(&part, &region.radar, &popup))
        Pause_Patch(dest, colors, image, {region.radar.left, region.radar.top}, {popup.left, popup.top}, part);
}

// The modal captures the legacy surface. Restore only missing pieces of
// its footprint, preserving the underlying list selection and edit caret.
inline void Pause_Modal_Base(Surface& dest, ConvertClass& colors, SHPStruct* shape,
    const PauseRegion& region, RECT popup)
{
    RECT part{}, hole{};
    if (!IntersectRect(&part, &region.bounds, &popup)) return;
    const POINT target{popup.left, popup.top};
    if (!IntersectRect(&hole, &part, &region.controls)) {
        Pause_Patch(dest, colors, shape, {}, target, part);
        return;
    }
    Pause_Patch(dest, colors, shape, {}, target, {part.left, part.top, part.right, hole.top});
    Pause_Patch(dest, colors, shape, {}, target, {part.left, hole.top, hole.left, hole.bottom});
    Pause_Patch(dest, colors, shape, {}, target, {hole.right, hole.top, part.right, hole.bottom});
    Pause_Patch(dest, colors, shape, {}, target, {part.left, hole.bottom, part.right, part.bottom});
}

void Restore_Pause_Modal_Base(Surface& surface, RECT area);

} // namespace YR::Display
