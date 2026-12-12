// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "display/game_menu.h"
#include "display/menu_paint.h"
#include "convert.h"
#include "msanim.h"

namespace YR::Display {

// SHAPE_WIN_REL, index zero transparent. Copy raw artwork and the active
// conversion table, including lazy MIX references. A reused frame can have
// many destinations in one batch (e.g. the static empty button rows).
struct MenuShapeFrame {
    Rect bounds{};
    unsigned palette{}, indices{};
    bool ready{};

    void Load(MenuPaint& paint, const SHPStruct* shape, ConvertClass* drawer, int frame)
    {
        if (paint.failed) return;
        if (!shape || !drawer || drawer->Bytes_Per_Pixel() != 2 || !drawer->Get_Translate_Table()) {
            paint.failed = true;
            return;
        }
        if (shape->Flags == -1) {
            auto& reference = const_cast<SHPReference&>(static_cast<const SHPReference&>(*shape));
            if (!reference.Loaded) reference.Load();
            shape = reference.Data;
        }
        if (!shape || frame < 0 || frame >= shape->Get_Count()) {
            paint.failed = true;
            return;
        }
        bounds = shape->GetFrameBounds(frame);
        if (!bounds.Width || !bounds.Height) {
            ready = true;
            return;
        }
        const auto* data = shape->GetPixels(frame);
        if (!data || bounds.Width < 0 || bounds.Width > 4096 || bounds.Height < 0 || bounds.Height > 4096) {
            paint.failed = true;
            return;
        }
        palette = paint.Copy(drawer->Get_Translate_Table(), 512);
        indices = unsigned(paint.bytes.size());
        const unsigned length = bounds.Width * bounds.Height;
        if (paint.failed || length > MenuPaint::MaxBytes - indices) {
            paint.failed = true;
            return;
        }
        if (shape->HasCompression(frame)) {
            paint.bytes.resize(indices + length);
            if (!Decode_Menu_Shp_Rows(data, bounds.Width, bounds.Height, paint.bytes.data() + indices)) {
                paint.failed = true;
                return;
            }
        } else paint.Copy(data, length);
        ready = true;
    }

    void Draw(MenuPaint& paint, Point2D at, RECT clip) const
    {
        if (!ready || paint.failed) return;
        const LONG x = at.X + bounds.X, y = at.Y + bounds.Y;
        const RECT source{x, y, x + bounds.Width, y + bounds.Height};
        RECT dst{};
        if (!IntersectRect(&dst, &source, &clip)) return;
        const unsigned offset = indices + (dst.top - y) * bounds.Width + (dst.left - x);
        paint.Append({dst, 8, offset, unsigned(bounds.Width), offset - palette});
    }
};

inline void Menu_Shape(MenuPaint& paint, const SHPStruct* shape, ConvertClass* drawer,
    int frame, Point2D at, RECT clip)
{
    MenuShapeFrame art;
    art.Load(paint, shape, drawer, frame);
    art.Draw(paint, at, clip);
}

// The main menu slides only the button rows. Partly transparent phases
// accumulate, including the lead-in steps which are never presented. Each
// distinct SHP frame is decoded once for this transition. Keep at most one
// command per change of phase per row, with no per-frame lookup by HWND.
struct MenuSlide {
    MenuPaint paint;
    MenuShapeFrame frames[17];
    unsigned previous[32]{};

    void Step(const SHPStruct* buttons, ConvertClass* convert, const Rect& row, int count, int active,
        bool exitButton, int exitY, bool reverse, int step, const int* order)
    {
        if (count < 1 || count > 32 || active < 0 || active + int(exitButton) > count) {
            paint.failed = true;
            return;
        }
        const RECT clip{row.X, row.Y, row.X + row.Width, row.Y + row.Height * count};
        // The existing sequence staggers rows at different steps. Each
        // visible row has its own phase. No hidden windows are queried.
        for (int i = 0; i < count; ++i) {
            const bool last = exitButton && i == count - 1;
            const bool empty = !last && i >= active;
            const int phase = step - order[i];
            const int start = empty ? 0 : 1;
            const int frame = phase < 0 ? (reverse ? 10 : start)
                : phase >= 6 ? (reverse ? start : 10)
                : (empty ? 11 : 5) + (reverse ? 5 - phase : phase);
            if (previous[i] == unsigned(frame + 1)) continue;
            auto& art = frames[frame];
            if (!art.ready) art.Load(paint, buttons, convert, frame);
            if (paint.failed || art.bounds.Y < 0 || art.bounds.Y + art.bounds.Height > row.Height
                || (last && exitY != row.Y + i * row.Height)) {
                paint.failed = true;
                return;
            }
            previous[i] = frame + 1;
            art.Draw(paint, {row.X, row.Y + row.Height * i}, clip);
        }
    }
};

} // namespace YR::Display
