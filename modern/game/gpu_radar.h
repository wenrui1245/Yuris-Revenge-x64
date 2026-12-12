// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "display/dx11_radar.h"
#include "game/gpu_hud_shape.h"
#include "rgb.h"

#include <atomic>
#include <new>

namespace YR::Display {

bool Radar_Enabled();

// Keep the last successfully copied HUD immutable while collecting the next
// changes. Usually two buffers suffice. If a partial copy is pending, the old
// source and the visible copy may both be live. Never recycle a borrowed layer.
class RadarWriter {
    std::shared_ptr<RadarLayer> current, spare;
    bool sealed = false;

    static void Copy_Changes(RadarLayer& target, const RadarLayer& source)
    {
        if (!target.revision || target.revision != source.previous) {
            target = source;
            return;
        }
        // Only the changed span differs between the two alternating snapshots.
        const auto first = (source.top * source.width + source.left) * source.stride;
        const auto last = ((source.bottom - 1) * source.width + source.right) * source.stride;
        std::memcpy(target.words.data() + first, source.words.data() + first, (last - first) * sizeof(unsigned));
    }

public:
    const RadarLayer* Get() const { return current.get(); }
    std::shared_ptr<const RadarLayer> Freeze() { sealed = true; return current; }

    void Start(unsigned width, unsigned height, unsigned stride, unsigned initial = 0)
    {
        current = std::make_shared<RadarLayer>();
        current->width = width;
        current->height = height;
        current->stride = stride;
        current->words.assign(std::size_t(width) * height * stride, initial);
        sealed = true;
        Change(0, 0, width, height);
    }

    RadarLayer& Change(unsigned left, unsigned top, unsigned right, unsigned bottom)
    {
        if (sealed) {
            static std::atomic<std::uint64_t> serial{0};
            const auto previous = current->revision;
            if (current.use_count() > 1) {
                if (spare.use_count() != 1) spare = std::make_shared<RadarLayer>();
                Copy_Changes(*spare, *current);
                current.swap(spare);
            }
            current->previous = previous;
            current->revision = serial.fetch_add(1, std::memory_order_relaxed) + 1;
            current->left = left;
            current->top = top;
            current->right = right;
            current->bottom = bottom;
            sealed = false;
        } else {
            current->left = (std::min)(left, current->left);
            current->top = (std::min)(top, current->top);
            current->right = (std::max)(right, current->right);
            current->bottom = (std::max)(bottom, current->bottom);
        }
        return *current;
    }
};

// Runtime-only state. Retained copies own their data independently of the map,
// the two legacy surfaces and the save/load lifetime of RadarClass.
class RadarCapture {
    RadarWriter terrain, dots;
    Surface* background = nullptr;
    Surface* image = nullptr;

    static bool Restore_Surface(Surface& surface, const RadarMap& data, bool ground)
    {
        auto* pixels = static_cast<unsigned short*>(surface.Lock());
        if (!pixels) return false;
        data.Replay(pixels, surface.Stride() / 2, ground);
        surface.Unlock();
        return true;
    }

public:
    RadarMap Snapshot() { return {terrain.Freeze(), dots.Freeze()}; }
    void Reset() { *this = {}; }
    bool Matches(const Surface* radar) const { return image && image == radar; }
    void Attach(Surface* radar) { if (background) image = radar; }

    bool Restore(bool end)
    {
        if (!background) return false;
        const auto data = Snapshot();
        if (image && !Restore_Surface(*image, data, false)) return false;
        if (end) {
            if (!Restore_Surface(*background, data, true)) return false;
            Reset();
        }
        return true;
    }

    bool Set_Dot(const Point2D& point, unsigned state)
    {
        const auto x = unsigned(point.X), y = unsigned(point.Y);
        const auto* layer = dots.Get();
        if (!layer || x >= layer->width || y >= layer->height) return false;
        const unsigned index = x + y * layer->width;
        if (layer->words[index] != state) {
            try {
                dots.Change(x, y, x + 1, y + 1).words[index] = state;
            } catch (const std::bad_alloc&) {
                Restore(true);
                return false;
            }
        }
        return true;
    }

    bool Sample(Surface& target, const RGBClass* cells, int columns, int rows,
        const Rect& patch, float zoom, bool initial)
    {
        static_assert(sizeof(RGBClass) == 3);
        const int width = target.Get_Width(), height = target.Get_Height();
        if (initial) Reset();
        if (!cells || width <= 0 || width > 140 || height <= 0 || height > 108 ||
            columns <= 0 || columns > 1024 || rows <= 0 || rows > 1024 || !(zoom > 0) ||
            patch.X < 0 || patch.Y < 0 || patch.X + patch.Width > width || patch.Y + patch.Height > height ||
            (!initial && background != &target)) return false;
        if (!patch.Is_Valid()) return !initial;
        const float dx = float(columns) / width, dy = float(rows) / height;
        try {
            if (initial) {
                const unsigned stride = 5 + ((unsigned(dx) + 2) * (unsigned(dy) + 2) * 3 + 3) / 4;
                if (stride > 65536 || std::size_t(width) * height * stride > 2 * 1024 * 1024) return false;
                terrain.Start(width, height, stride);
                dots.Start(width, height, 1, RadarMap::Black);
                background = &target;
            }
            auto& layer = terrain.Change(patch.X, patch.Y, patch.X + patch.Width, patch.Y + patch.Height);
            layer.stepX = dx;
            layer.stepY = dy;
            layer.inverseArea = float(1.0 / (dx * dy));
            // Copy raw source spans only on map creation and real terrain edits.
            // The original phase restarts per patch, including its clamped last
            // sample. Uploading the latest full cell array loses that history.
            float sy = patch.Y / zoom;
            for (int y = patch.Y; y < patch.Y + patch.Height; ++y, sy += dy) {
                const int y0 = (std::min)(rows, int(sy));
                const int y1 = (std::min)(rows, int(sy + dy) + 1);
                float sx = patch.X / zoom;
                for (int x = patch.X; x < patch.X + patch.Width; ++x, sx += dx) {
                    const int x0 = (std::min)(columns, int(sx));
                    const int x1 = (std::min)(columns, int(sx + dx) + 1);
                    const float edges[] = {float(x0 + 1) - sx, (sx + dx) - float(x1 - 1),
                        float(y0 + 1) - sy, (sy + dy) - float(y1 - 1)};
                    auto* entry = layer.words.data() + (x + y * width) * layer.stride;
                    std::memcpy(entry, edges, sizeof(edges));
                    entry[4] = unsigned(x1 - x0) | (unsigned(y1 - y0) << 16);
                    auto* dst = reinterpret_cast<unsigned char*>(entry + 5);
                    const auto length = (x1 - x0) * sizeof(RGBClass);
                    for (int v = y0; v < y1; ++v, dst += length)
                        std::memcpy(dst, cells + v * columns + x0, length);
                }
            }
            return true;
        } catch (const std::bad_alloc&) {
            if (initial) Reset();
            else Restore(true);
            return false;
        }
    }
};

inline thread_local RadarCapture radarCapture;

bool Try_Queue_Radar_Map(Surface& target, const Surface& radar, const Rect& area, const Rect& dirty,
    const Rect& view, unsigned short color);

} // namespace YR::Display
