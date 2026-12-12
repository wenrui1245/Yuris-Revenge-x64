// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "display/frame_damage.h"
#include "display/game_display.h"
#include "dsurface.h"

namespace YR::Display {

// Only these one or two opaque copies write the visible surface between the
// outer locks. Nested Bit_Blit unlocks cannot report their individual damage.
// Keep the ordinary locks (including sprite replay) and any prior invalidation.
inline FrameDamage Copy_Menu_Frame(Surface& target, const Surface& source, bool frontEnd,
    const Rect& to, const Rect& from, const Rect* panelTo = nullptr, const Rect* panelFrom = nullptr)
{
    auto* visible = frontEnd ? dynamic_cast<DSurface*>(&target) : nullptr;
    const bool bounded = visible && &target != &source && !target.Is_Locked()
        && !target.Is_Direct_Draw() && !source.Is_Direct_Draw()
        && target.Bytes_Per_Pixel() == 2 && source.Bytes_Per_Pixel() == 2;
    const bool output = target.Lock() != nullptr;
    const bool input = source.Lock() != nullptr;
    const auto copy = [&](Rect dest, Rect src) {
        if (!target.Blit_From(dest, source, src, false, true) || !bounded || !output || !input
            || dest.Width != src.Width || dest.Height != src.Height) return FrameDamage::Full();
        // Match Prep_For_Blit: a clipped source can also shift the destination.
        const auto d = target.Get_Rect(), s = source.Get_Rect();
        if (!XSurface::Clip_Software_Copy(dest, d, d, src, s, s)) return FrameDamage::Full();
        return FrameDamage::Region({dest.X, dest.Y, dest.X + dest.Width, dest.Y + dest.Height});
    };
    auto damage = copy(to, from);
    if (panelTo && panelFrom) damage = damage.With(copy(*panelTo, *panelFrom));
    if (input && !source.Unlock()) damage = FrameDamage::Full();
    if (output && damage.edges != FrameDamage::Full().edges) {
        // The window can consume only one RECT from Unlock_Region. Publish
        // the pair atomically after the outer lock has actually retired.
        const Rect unchanged(0, 0, 0, 0);
        if (visible->Unlock_Region(&unchanged)) {
            if (visible->Uses_Window_Presentation()) Request_Menu_Present(damage);
            return damage;
        }
    } else if (output && target.Unlock()) {
        return damage;
    }
    if (visible && visible->Uses_Window_Presentation()) Request_Game_Present();
    return FrameDamage::Full();
}

} // namespace YR::Display
