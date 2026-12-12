// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "game/gpu_hud_shape.h"
#include "game/gpu_radar.h"

#include <array>
#include <algorithm>
#include <cstring>
#include <memory>
#include <new>
#include <optional>
#include <utility>
#include <vector>

namespace YR::Display {

// Source pixels and palette can be discarded or changed as soon as Draw_It returns.
// Camera movement can keep this snapshot without copying its SHP data.
struct SidebarHudShapes {
    Rect bounds{0, 0, 0, 0};
    bool hasButtons = false;
    std::array<unsigned short, 256> palette{};
    std::vector<SpriteRasterCommand> commands;
    std::vector<SpriteRasterRow> rows;
    std::vector<unsigned> bytes;

    bool Append(const HudShapeDraw& draw)
    {
        const auto firstRow = static_cast<unsigned>(rows.size());
        const auto firstWord = bytes.size();
        const auto store = [&](const unsigned char* data, unsigned size) {
            const auto offset = static_cast<unsigned>(bytes.size() * sizeof(unsigned));
            bytes.resize(bytes.size() + (size + 3) / 4);
            std::memcpy(reinterpret_cast<unsigned char*>(bytes.data()) + offset, data, size);
            return offset;
        };
        try {
            if (Append_Hud_Shape_Rows(draw, store, [&](auto row) { rows.push_back(row); })) {
                commands.push_back(Hud_Shape_Command(draw, firstRow, 0, 0));
                if (commands.size() == 1) std::copy_n(draw.palette, palette.size(), palette.begin());
                bounds = bounds.Is_Valid() ? Union(bounds, draw.dest) : draw.dest;
                return true;
            }
        } catch (const std::bad_alloc&) {
        }
        rows.resize(firstRow);
        bytes.resize(firstWord);
        return false;
    }

    void Publish(const Point2D& shift, std::vector<SpriteRasterCommand>& outCommands,
        std::vector<SpriteRasterRow>& outRows, std::vector<unsigned>& outBytes, std::vector<unsigned>& tables) const
    {
        // Rebase once per publication since the preceding tactical packet can change size.
        const auto rowOffset = static_cast<unsigned>(outRows.size());
        const auto byteOffset = static_cast<unsigned>(outBytes.size() * sizeof(unsigned));
        const auto shade = static_cast<unsigned>(tables.size());
        const auto colors = shade + static_cast<unsigned>(palette.size());
        tables.resize(colors, 0);
        tables.insert(tables.end(), palette.begin(), palette.end());
        outBytes.insert(outBytes.end(), bytes.begin(), bytes.end());
        for (auto row : rows) {
            row.rleOffset += byteOffset;
            outRows.push_back(row);
        }
        for (auto command : commands) {
            command.x += shift.X;
            command.y += shift.Y;
            command.firstRow += rowOffset;
            command.shadeOffset = shade;
            command.paletteOffset = colors;
            outCommands.push_back(command);
        }
    }
};

// Keep both view positions inline. Only SHP storage is shared so moving the
// camera neither allocates a new pass nor changes the last successful copy.
struct SidebarHudPass {
    Surface* target = nullptr;
    Rect bounds{0, 0, 0, 0};
    std::shared_ptr<SidebarHudShapes> shapes;
    RadarMap radar;
    Rect map{0, 0, 0, 0};
    Rect view{0, 0, 0, 0};
    unsigned short ink = 0;

    Rect Radar_Bounds() const { return map.Is_Valid() ? map : view; }
    void Update_Bounds() { bounds = shapes ? Union(shapes->bounds, Radar_Bounds()) : Radar_Bounds(); }

    bool Append(const HudShapeDraw& draw)
    {
        if (!shapes) {
            try {
                shapes = std::make_shared<SidebarHudShapes>();
            } catch (const std::bad_alloc&) {
                return false;
            }
        }
        if (shapes.use_count() != 1) return false;
        if (!shapes->Append(draw)) {
            if (shapes->commands.empty()) shapes.reset();
            return false;
        }
        Update_Bounds();
        return true;
    }

    // Match Draw_Rect's inclusive endpoints without submitting duplicate corners.
    template<class Paint>
    void View_Edges(Paint paint) const
    {
        paint(Rect(view.X, view.Y, view.Width, 1));
        if (view.Height > 1) paint(Rect(view.Bottom_Left(), view.Width, 1));
        if (view.Height > 2) {
            paint(Rect(view.X, view.Y + 1, 1, view.Height - 2));
            if (view.Width > 1) paint(Rect(view.X + view.Width - 1, view.Y + 1, 1, view.Height - 2));
        }
    }

    void Publish(const Point2D& shift, std::vector<SpriteRasterCommand>& outCommands,
        std::vector<SpriteRasterRow>& outRows, std::vector<unsigned>& outBytes, std::vector<unsigned>& tables) const
    {
        if (shapes) shapes->Publish(shift, outCommands, outRows, outBytes, tables);
        if (!view.Is_Valid()) return;
        // All solid edges share a single empty row, even after a nonempty tactical packet.
        const auto row = static_cast<unsigned>(outRows.size());
        outRows.push_back({0, 0, SpriteRasterRow::FlatDepth});
        if (map.Is_Valid()) {
            outCommands.push_back({map.X + shift.X, map.Y + shift.Y, map.Width, map.Height,
                row, 0, 0, 0, 0, SceneRasterMode::Radar, 0});
        }
        View_Edges([&](const Rect& edge) {
            outCommands.push_back({edge.X + shift.X, edge.Y + shift.Y, edge.Width, edge.Height,
                row, 0, 0, 0, ink, SceneRasterMode::Solid, 0});
        });
    }
};

struct SidebarHudCopy {
    std::optional<SidebarHudPass> pass;
    Surface* target = nullptr;
    Point2D shift{0, 0};
    bool pending = false;

    Rect Bounds() const { return pass ? pass->bounds + shift : Rect(0, 0, 0, 0); }
    const RadarMap* Radar() const { return pass && pass->map.Is_Valid() ? &pass->radar : nullptr; }
};

} // namespace YR::Display
