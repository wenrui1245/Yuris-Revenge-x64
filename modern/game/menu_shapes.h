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

} // namespace YR::Display
