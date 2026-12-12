// SPDX-License-Identifier: GPL-3.0-or-later
// Included by gpu_sprite_batch.cpp to share the retained HUD replay decoder.
namespace {
thread_local RadarOverlayScope* radarScope = nullptr;
thread_local std::shared_ptr<RadarOverlays> radarScratch, radarLast;
}

void RadarOverlays::Replay(unsigned short* dest, int pitch, Point2D origin) const
{
    for (const auto& command : commands) {
        auto* at = dest + (command.y - origin.Y) * pitch + (command.x - origin.X);
        const auto& row = rows[command.firstRow];
        if (command.mode == SceneRasterMode::RadarAlarm) {
            Replay_Line(command, bytes.data() + row.rleOffset / 4, at, pitch);
            continue;
        }
        const auto* palette = palettes.data() + command.paletteOffset;
        for (int y = 0; y < command.height; ++y) {
            Decode_Row(command, rows[command.firstRow + y], reinterpret_cast<const unsigned char*>(bytes.data()),
                nullptr, [&](int x, unsigned index, int) { at[y * pitch + x] = palette[index]; });
        }
    }
}

RadarOverlayScope::RadarOverlayScope(Surface* image)
    : target(!radarScope && radarCapture.Matches(image) ? image : nullptr)
{
    if (target) radarScope = this;
}

RadarOverlayScope::~RadarOverlayScope()
{
    if (radarScope == this) radarScope = nullptr;
    if (draws) {
        radarScratch = std::move(radarLast);
        radarLast = std::move(draws);
    }
}

bool RadarOverlayScope::Prepare()
{
    if (draws) return true;
    if (radarScratch.use_count() == 1) {
        draws = std::move(radarScratch);
        draws->Clear();
    } else {
        try {
            draws = std::make_shared<RadarOverlays>();
        } catch (const std::bad_alloc&) {
            return false;
        }
    }
    return true;
}

void RadarOverlayScope::Restore()
{
    if (!target) return;
    if (radarCapture.Restore(false) && draws && !draws->commands.empty()) {
        if (auto* pixels = static_cast<unsigned short*>(target->Lock())) {
            draws->Replay(pixels, target->Stride() / 2);
            target->Unlock();
        }
    }
    target = nullptr;
}

bool RadarOverlayScope::Line(Surface& surface, Point2D start, Point2D end, const RGBClass& from,
    const RGBClass& to, float& step, float& phase)
{
    auto* scope = radarScope;
    if (!scope || scope->target != &surface) return false;
    if (!Clip_Line_To_Rect(start, end, surface.Get_Rect())) return true;
    if (std::isfinite(step) && std::isfinite(phase) && scope->Prepare() &&
        scope->draws->Append_Line(start, end, from, to, step, phase)) return true;
    scope->Restore();
    return false;
}

bool RadarOverlayScope::Beacon(Surface& surface, ConvertClass& convert, const ShapeSet* shape, int frame,
    const Point2D& position, const Rect& bounds)
{
    auto* scope = radarScope;
    if (!scope || scope->target != &surface) return false;
    const auto draw = Describe_Hud_Shape(surface, convert, shape, frame, position, bounds,
        ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL));
    if (draw && scope->Prepare() && scope->draws->Append_Shape(*draw)) {
        convert.Set_Remap(nullptr);
        return true;
    }
    scope->Restore();
    return false;
}

std::shared_ptr<const RadarOverlays> RadarOverlayScope::Snapshot(const Surface& surface)
{
    return radarScope && radarScope->target == &surface ? radarScope->draws : nullptr;
}
