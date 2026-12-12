// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "game/menu_shapes.h"
#include "draw.h"

namespace YR::Display {

// A slide borrows its MIX resources only for the duration of
// DrawCampaignMenuTransition. The two copy rectangles need not be adjacent.
struct MenuTransition {
    struct Source {
        const SHPStruct* shape;
        ConvertClass* drawer;
    };
    struct Layout {
        Source button, rail, title, lid, screen, background;
        Rect row, panel, heading, top, main;
        int exitY, inset;
        bool animateRail, animateTitle, animateMain;
    };

    static constexpr int MaxRows = 32, MaxSteps = MaxRows + 9;
    MenuTransition() = default;
    MenuTransition(const MenuTransition&) = delete;
    MenuTransition& operator=(const MenuTransition&) = delete;
    MenuPaint paint;
    unsigned ends[MaxSteps]{};

    void Build(const Layout& layout, const Rect& strip, int count, int active, bool exitButton,
        bool reverse, const int* order, int steps)
    {
        if (count < 1 || count > MaxRows || active < 0 || active + int(exitButton) > count
            || steps < 1 || steps > MaxSteps || !strip.Is_Valid() || layout.row.Height <= 0
            || (layout.animateMain && (!layout.main.Is_Valid() || layout.main.X + layout.main.Width > strip.X))) {
            paint.failed = true;
            return;
        }
        const auto& row = layout.row;
        const int y = row.Y + (layout.animateRail ? row.Height : 0);
        const int rows = count - int(exitButton);
        const bool shared = exitButton && layout.exitY < y + rows * row.Height;
        if (shared && (!rows || layout.exitY < y + (rows - 1) * row.Height)) {
            paint.failed = true;
            return;
        }
        const int separate = rows - int(shared);
        firstRowY = y;
        rowHeight = row.Height;
        const auto clip = [](Rect r) { return RECT{r.X, r.Y, r.X + r.Width, r.Y + r.Height}; };
        const RECT side = clip(strip);
        const unsigned limit = count + (steps - 1) * 9 + steps * 4;
        paint.quads.reserve(limit);
        writes.reserve(limit);
        paint.bytes.reserve(layout.animateMain ? MenuPaint::MaxBytes : layout.animateTitle ? 512 * 1024 : 128 * 1024);

        // Record once per transition. All rows have independent start times.
        // The rail and screen always start at zero. The title may start
        // before zero on the way out. Never drop the invisible lead-in.
        for (int step = 0; step < steps && !paint.failed; ++step) {
            const int phase = step - order[count + 1];
            const bool panelChanged = step == 0 || (layout.animateRail && step <= 6)
                || (layout.animateTitle && phase >= 0 && phase <= 6);
            const auto rail = [&](int frame) {
                Add(Rail, rails[frame], layout.rail, frame, layout.panel.Top_Left(), side, true);
            };
            if (panelChanged && layout.animateRail && step >= 6 && !reverse) rail(6);
            if (panelChanged && layout.animateTitle) {
                const bool moving = phase >= 0 && phase < 6;
                const int index = moving ? 1 : phase < 0 ? !reverse : reverse;
                Add(Title, titles[index], layout.title, index,
                    (moving ? layout.heading : layout.top).Top_Left(), side);
                if (moving) {
                    const int frame = reverse ? 5 - phase : phase;
                    Add(Lid, lids[frame], layout.lid, frame, layout.top.Top_Left(), side);
                }
            }
            if (panelChanged && layout.animateRail) {
                if (step < 6) rail(reverse ? 6 - step : 1 + step);
                else if (reverse) rail(0);
            }
            // Row i starts at i + 1. After the initial paint at most seven
            // rows change (six phases and the settled image). Reapply both
            // layers at a shared exit: its transparent pixels must expose
            // the lower row even if only the upper frame changes.
            const int first = step > 7 ? step - 7 : 0;
            const int past = step && step < separate ? step : separate;
            const auto button = [&](int i, bool last) {
                const bool empty = !last && i >= active;
                const int delta = step - order[i];
                const int start = empty ? 0 : 1;
                const int frame = delta < 0 ? (reverse ? 10 : start)
                    : delta >= 6 ? (reverse ? start : 10)
                    : (empty ? 11 : 5) + (reverse ? 5 - delta : delta);
                Add(i, buttons[frame], layout.button, frame, {row.X, last ? layout.exitY : y + row.Height * i}, side);
            };
            for (int i = first; i < past; ++i) button(i, false);
            if (shared) button(rows - 1, false);
            if (exitButton) button(count - 1, true);
            if (layout.animateMain && step <= (reverse ? 5 : 6)) {
                const bool settled = step == 6;
                const int frame = settled ? 0 : reverse ? 5 - step : step;
                auto at = layout.main.Top_Left();
                if (!settled) at.X += layout.inset;
                Add(Screen, screens[settled ? 6 : frame], settled ? layout.background : layout.screen,
                    frame, at, clip(layout.main));
            }
            ends[step] = unsigned(paint.quads.size());
        }
    }

    // Submit one immutable buffer. A missing batch on a later step is a
    // failed submission, so the caller can replay through that step.
    const MenuPaint& Step(int step, bool first)
    {
        auto& list = first ? paint : advance;
        list.transitionCount = ends[step];
        return list;
    }

    // Return the first unpresented step. On failure the original software
    // loop replays the prefix without repeating audio, delays or messages.
    template<class Submit, class Seed, class Present>
    int Play(int first, int end, Submit submit, Seed seed, Present present)
    {
        int step = first;
        if (!paint.failed) {
            try {
                for (; step < end; ++step) {
                    if (!submit(Step(step, step == first)) || (step == first && !seed())) break;
                    present(step);
                }
            } catch (const std::bad_alloc&) {
            }
        }
        return step;
    }

    // DefaultHandler copies the completed dialog immediately after the
    // slide. One bounded pass over the recorded writes drops exact repeats
    // and writes hidden by a later opaque frame on the same track. Keep the
    // whole-window clip here, including the shifted row outside the strip.
    unsigned Finish(Surface& surface) const
    {
        unsigned draws = 0;
        const Rect window = surface.Get_Rect();
        for (const auto& w : writes) {
            const auto& end = writes[last[w.track]];
            if (&w != &end && Contains(end, w) && (w.art == end.art || end.art->Opaque(paint))) continue;
            Draw_Shape(surface, *w.source.drawer, reinterpret_cast<const ShapeSet*>(w.source.shape),
                w.frame, w.at, window, SHAPE_WIN_REL);
            ++draws;
        }
        return draws;
    }

private:
    enum { Rail = MaxRows, Title, Lid, Screen };
    struct Frame : MenuShapeFrame {
        bool checked{}, opaque{};
        bool Opaque(const MenuPaint& list)
        {
            // The SHP transparency flag cannot prove that index 0 is
            // absent. Check only a covering terminal source, once even if
            // several rows share it. Never inspect a screen or a surface.
            if (!checked) {
                opaque = !std::memchr(list.bytes.data() + indices, 0, bounds.Width * bounds.Height);
                checked = true;
            }
            return opaque;
        }
    } buttons[17], rails[7], titles[2], lids[6], screens[7];
    struct Write {
        Source source;
        Frame* art;
        Point2D at;
        int track, frame;
    };
    MenuPaint advance;
    std::vector<Write> writes;
    unsigned last[Screen + 1]{};
    int firstRowY{}, rowHeight{};

    static bool Contains(const Write& outer, const Write& inner)
    {
        const auto a = outer.art->bounds + outer.at, b = inner.art->bounds + inner.at;
        return a.X <= b.X && a.Y <= b.Y && a.X + a.Width >= b.X + b.Width && a.Y + a.Height >= b.Y + b.Height;
    }

    void Add(int track, Frame& art, Source source, int frame, Point2D at, RECT clip, bool trailingSkip = false)
    {
        if (!art.ready) art.Load(paint, source.shape, source.drawer, frame, trailingSkip);
        if (paint.failed || !art.bounds.Is_Valid()) return;
        // Skip held rows only when artwork stays in its own band. The
        // title and rail may overlap each other, never the moving rows.
        const auto r = art.bounds + at;
        if (r.X < clip.left || r.X + r.Width > clip.right
            || (track < Rail && (r.Y < at.Y || r.Y + r.Height > at.Y + rowHeight))
            || (track >= Rail && track < Screen && r.Y + r.Height > firstRowY)
            || (track == Screen && (r.Y < clip.top || r.Y + r.Height > clip.bottom))) {
            paint.failed = true;
            return;
        }
        last[track] = unsigned(writes.size());
        writes.push_back({source, &art, at, track, frame});
        art.Draw(paint, at, clip);
    }
};

} // namespace YR::Display
