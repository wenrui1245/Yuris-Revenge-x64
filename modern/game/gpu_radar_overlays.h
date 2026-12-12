// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "game/gpu_radar.h"

#include <bit>
#include <cmath>
#include <utility>

namespace YR::Display {

// The CPU advances the legacy floating-point animation clock. Each edge starts
// where the clipped preceding edge left it, even at a bounce. Multiplying
// step by distance changes the truncation of individual RGB channels.
struct RadarOverlays {
    Rect bounds{0, 0, 0, 0};
    std::vector<SpriteRasterCommand> commands;
    std::vector<SpriteRasterRow> rows;
    std::vector<unsigned> bytes;

    void Clear()
    {
        bounds = Rect(0, 0, 0, 0);
        commands.clear();
        rows.clear();
        bytes.clear();
    }

    bool Append_Line(Point2D start, Point2D end, const RGBClass& from, const RGBClass& to,
        float& step, float& phase)
    {
        if (start.X > end.X) std::swap(start, end);
        const Rect rect(start.X, (std::min)(start.Y, end.Y), end.X - start.X + 1, std::abs(end.Y - start.Y) + 1);
        const unsigned count = (std::max)(rect.Width, rect.Height);
        const auto first = static_cast<unsigned>(bytes.size());
        const auto color = [](const RGBClass& rgb) {
            return unsigned((rgb.Get_Red() << 16) | (rgb.Get_Green() << 8) | rgb.Get_Blue());
        };
        const auto row = static_cast<unsigned>(rows.size());
        try {
            bytes.resize(first + count);
            rows.push_back({first * 4u, count * 4u, SpriteRasterRow::FlatDepth});
            commands.push_back({rect.X, rect.Y, rect.Width, rect.Height, row, color(from),
                color(to), int(start.Y > end.Y), 0, SceneRasterMode::RadarAlarm, 0});
        } catch (const std::bad_alloc&) {
            bytes.resize(first);
            rows.resize(row);
            return false;
        }
        for (unsigned i = 0; i < count; ++i) {
            bytes[first + i] = std::bit_cast<unsigned>(phase);
            phase += step;
            if (phase < 0.0f && step < 0.0f) {
                phase = 0.0f;
                step = -step;
            } else if (phase > 1.0f && step > 0.0f) {
                phase = 1.0f;
                step = -step;
            }
        }
        bounds = bounds.Is_Valid() ? Union(bounds, rect) : rect;
        return true;
    }

    static void Replay_Line(const SpriteRasterCommand& command, const unsigned* phase,
        unsigned short* dest, int pitch)
    {
        const auto unpack = [](unsigned c) { return RGBClass(c >> 16, (c >> 8) & 255, c & 255); };
        const auto from = unpack(command.shadeOffset), to = unpack(command.paletteOffset);
        const int dx = command.width - 1, dy = command.height - 1;
        const int major = (std::max)(dx, dy), minor = (std::min)(dx, dy);
        for (int i = 0; i <= major; ++i) {
            const int offset = major ? (i * minor + (major - 1) / 2) / major : 0;
            const int x = dx > dy ? i : offset;
            const int y = dx > dy ? offset : i;
            RGBClass rgb;
            rgb.Lerp(from, to, std::bit_cast<float>(phase[i]));
            dest[x + (command.baseZ ? dy - y : y) * pitch] = DSurface::Build_Hicolor_Pixel(rgb);
        }
    }

    void Replay(unsigned short* dest, int pitch) const;

    void Publish(const Point2D& shift, std::vector<SpriteRasterCommand>& outCommands,
        std::vector<SpriteRasterRow>& outRows, std::vector<unsigned>& outBytes) const
    {
        // Only the current visible edges are relocated, once per publication.
        const auto first = static_cast<unsigned>(outRows.size());
        const auto offset = static_cast<unsigned>(outBytes.size()) * 4u;
        outBytes.insert(outBytes.end(), bytes.begin(), bytes.end());
        for (auto row : rows) {
            row.rleOffset += offset;
            outRows.push_back(row);
        }
        for (auto command : commands) {
            command.firstRow += first;
            command.x += shift.X;
            command.y += shift.Y;
            outCommands.push_back(command);
        }
    }
};

// Only intercept the event and beacon calls made between the map update
// and its sidebar copy. A failed capture restores all preceding layers once.
class RadarOverlayScope {
public:
    explicit RadarOverlayScope(Surface* image);
    ~RadarOverlayScope();
    RadarOverlayScope(const RadarOverlayScope&) = delete;
    RadarOverlayScope& operator=(const RadarOverlayScope&) = delete;
    bool Active() const { return target != nullptr; }
    void Restore();
    static bool Line(Surface& surface, Point2D start, Point2D end, const RGBClass& from, const RGBClass& to,
        float& step, float& phase);
    static std::shared_ptr<const RadarOverlays> Snapshot(const Surface& surface);
private:
    Surface* target;
    std::shared_ptr<RadarOverlays> draws;
    bool Prepare();
};

} // namespace YR::Display
