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

inline bool Record_Pause_Art(PageCommands& list, const PauseRegion& region, ConvertClass& colors,
    SHPStruct* shape, bool popup)
{
    const auto rect = Pause_Rect(region.bounds);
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
