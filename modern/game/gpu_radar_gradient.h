// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "game/gpu_gradient_line.h"
#include "game/gpu_hud_shape.h"
#include <memory>
#include <vector>

namespace YR::Display {

// The radar source, sidebar and visible placement can be read or replaced
// independently. Share just the immutable edge parameters across those copies.
struct RadarGradients {
    Rect bounds{0, 0, 0, 0};
    std::vector<SpriteRasterCommand> commands;
    std::vector<SpriteRasterRow> rows;

    bool Append(const Point2D& start, const Point2D& end, unsigned from, unsigned to, float& step, float& position)
    {
        const auto first = commands.size();
        const auto row = static_cast<unsigned>(rows.size());
        try {
            Build_Gradient_Line(start, end, from, to, step, position, row,
                [&](const SpriteRasterCommand& c, const SpriteRasterRow& slope, bool initial) {
                    if (initial) rows.push_back(slope);
                    commands.push_back(c);
                });
            const Rect edge(start.X, (std::min)(start.Y, end.Y), end.X - start.X + 1, std::abs(end.Y - start.Y) + 1);
            bounds = Hud_Union(bounds, edge);
            return true;
        } catch (const std::bad_alloc&) {
            commands.resize(first);
            rows.resize(row);
            return false;
        }
    }

    void Replay(unsigned short* pixels, int pitch, const Point2D& origin) const
    {
        // Local source read or fallback only. Visit the retained blocks in draw order.
        for (const auto& c : commands) {
            Replay_Gradient_Line(c, rows[c.firstRow], pixels + (c.y - origin.Y) * pitch + c.x - origin.X, pitch);
        }
    }

    void Publish(const Point2D& shift, std::vector<SpriteRasterCommand>& out, std::vector<SpriteRasterRow>& data) const
    {
        // The preceding world packet can change size. Rebase the retained
        // commands once per publication, without reading either CPU surface.
        const auto first = static_cast<unsigned>(data.size());
        data.insert(data.end(), rows.begin(), rows.end());
        for (auto c : commands) {
            c.x += shift.X;
            c.y += shift.Y;
            c.firstRow += first;
            out.push_back(c);
        }
    }
};

struct RadarGradientSource {
    const Surface* surface = nullptr;
    std::shared_ptr<RadarGradients> lines;
    bool sealed = false;
};

} // namespace YR::Display
