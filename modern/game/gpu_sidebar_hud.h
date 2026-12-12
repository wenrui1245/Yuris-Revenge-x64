// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "game/gpu_hud_shape.h"

#include <array>
#include <algorithm>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

namespace YR::Display {

// One power-meter redraw. Source pixels and palette can be discarded or changed as soon
// as Draw_It returns. The sidebar and its last successful visible copy may need distinct passes.
struct SidebarHudPass {
    Surface* target;
    Rect bounds{0, 0, 0, 0};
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
        // Publication retains only the last meter pass. Rows and commands need rebasing once
        // per publication because the preceding tactical packet can change size each frame.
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

struct SidebarHudCopy {
    std::shared_ptr<const SidebarHudPass> pass;
    Surface* target = nullptr;
    Point2D shift{0, 0};
    bool pending = false;

    Rect Bounds() const { return pass ? pass->bounds + shift : Rect(0, 0, 0, 0); }
};

} // namespace YR::Display
