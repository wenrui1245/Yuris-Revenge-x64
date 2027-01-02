// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "game/frame_cost.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace YR::Display::WorldReplay {
enum class Kind : unsigned { Selected, Published, Count };
// Fixed caller identities: never retain a caller's pointer, surface, asset or
// rectangle. Unknown callers share one bucket instead of growing a registry.
enum class Source : unsigned {
    Lock, GetPixel, PutPixel, Draw, Read, Sidebar, Composite, Blit, Terrain,
    CopySource, CopyDestination, PartialWorld, PartialCopy, HudOverlap,
    Recovery, CpuRenderer, SubmitFailed, Other, Count
};
inline constexpr const char* Names[] = {
    "DSurface.Lock", "XSurface.Get_Pixel", "XSurface.Put_Pixel", "SpriteAccessScope.draw",
    "SpriteAccessScope.source", "SpriteAccessScope.sidebar", "SpriteAccessScope.composite",
    "SpriteAccessScope.blit", "TerrainAccessScope", "SpriteCopyScope.source",
    "SpriteCopyScope.destination", "SpriteCopyScope.partial_world", "SpriteCopyScope.partial_copy",
    "SpriteCopyScope.hud_overlap", "software_recovery", "cpu_renderer", "submit_failed", "other"
};
static_assert(std::size(Names) == unsigned(Source::Count));

inline Source Identify(const char* caller) noexcept
{
    if (!caller) return Source::Other;
    // Admission is only for FrameCost samples. These fixed comparisons avoid
    // a collection scan, allocation or a hash table on each CPU access.
    if (!std::strcmp(caller, "DSurface.Lock")) return Source::Lock;
    if (!std::strcmp(caller, "XSurface.Get_Pixel")) return Source::GetPixel;
    if (!std::strcmp(caller, "XSurface.Put_Pixel")) return Source::PutPixel;
    if (!std::strcmp(caller, "SpriteAccessScope.draw")) return Source::Draw;
    if (!std::strcmp(caller, "SpriteAccessScope.source")) return Source::Read;
    if (!std::strcmp(caller, "SpriteAccessScope.sidebar")) return Source::Sidebar;
    if (!std::strcmp(caller, "SpriteAccessScope.composite")) return Source::Composite;
    if (!std::strcmp(caller, "SpriteAccessScope.blit")) return Source::Blit;
    if (!std::strcmp(caller, "TerrainAccessScope")) return Source::Terrain;
    if (!std::strcmp(caller, "SpriteCopyScope.source")) return Source::CopySource;
    if (!std::strcmp(caller, "SpriteCopyScope.destination")) return Source::CopyDestination;
    if (!std::strcmp(caller, "SpriteCopyScope.partial_world")) return Source::PartialWorld;
    if (!std::strcmp(caller, "SpriteCopyScope.partial_copy")) return Source::PartialCopy;
    if (!std::strcmp(caller, "SpriteCopyScope.hud_overlap")) return Source::HudOverlap;
    if (!std::strcmp(caller, "software recovery")) return Source::Recovery;
    if (!std::strcmp(caller, "cpu_renderer")) return Source::CpuRenderer;
    if (!std::strcmp(caller, "submit_failed")) return Source::SubmitFailed;
    return Source::Other;
}
inline std::uint64_t Area(int width, int height) noexcept
{
    return width > 0 && height > 0 ? std::uint64_t(width) * unsigned(height) : 0;
}
struct Row {
    std::uint64_t calls{}, failures{}, area{}, commands{}, dependencies{}, ticks{}, maxTicks{};
    void Add(std::uint64_t pixels, std::size_t draws, std::size_t dependencyDraws,
        std::uint64_t elapsed, bool succeeded) noexcept
    {
        ++calls;
        failures += !succeeded;
        area += pixels;
        commands += draws;
        dependencies += dependencyDraws;
        ticks += elapsed;
        if (elapsed > maxTicks) maxTicks = elapsed;
    }
};
struct Totals {
    std::array<std::array<Row, unsigned(Source::Count)>, unsigned(Kind::Count)> rows{};
    std::uint64_t calls{};
};
// The producer and FrameCost own this thread's stream. Raster workers disable
// FrameCost, so they neither touch these counters nor contend with shutdown.
inline constinit thread_local Totals totals;

struct Scope {
    FrameCost::Timer& timer;
    Row* row{};
    std::uint64_t area{};
    std::size_t commands{}, dependencies{};
    bool succeeded{};
    Scope(FrameCost::Timer& cost, Kind kind, const char* caller, std::uint64_t pixels,
        std::size_t draws) noexcept : timer(cost), area(pixels), commands(draws)
    {
        if (FrameCost::active && timer.start)
            row = &totals.rows[unsigned(kind)][unsigned(Identify(caller))];
    }
    ~Scope()
    {
        if (!row) return;
        // Replace the existing Timer's end Record; do not read another clock.
        // Child timers have already closed before this scope is destroyed.
        const auto started = timer.start;
        const auto end = FrameCost::Record(timer.stage, started, timer.before);
        timer.start = 0;
        row->Add(area, commands, dependencies, end > started ? std::uint64_t(end - started) : 0, succeeded);
        ++totals.calls;
    }
};
} // namespace YR::Display::WorldReplay
