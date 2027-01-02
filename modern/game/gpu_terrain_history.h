// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include "abuffer.h"
#include "zbuffer.h"
#include "game/gpu_shroud.h"

namespace YR::Display {

// The background is the prefix of the existing draw stream at the successful
// TileSurface -> CompositeSurface copy. Never keep a second frame of commands.
struct TerrainHistory {
    const Surface* tile{};
    const Surface* composite{};
    const ZBuffer* depth{};
    const ABuffer* alpha{};
    RasterBufferAddress firstZ{}, firstA{};
    unsigned scroll{};
    Rect view{0, 0, 0, 0};
    std::size_t rows{}, bytes{}, tables{}, lookups{};
    // Limit additional live work independently of the initial viewport size.
    static constexpr std::size_t MaxRows = 1u << 18;
    // A pan can need clipped descriptors just before Save reclaims the
    // previous cuts. Bound this editing window separately from retained
    // storage. Pressure, Pack and Save still require MaxRows to retain it.
    static constexpr std::size_t MaxPanRows = MaxRows + MaxRows / 16;
    static constexpr std::size_t MaxWords = 1u << 21;
    static constexpr std::size_t MaxTables = 1u << 22;
    static constexpr std::size_t MaxLookups = 512;
    // A pan may expose hundreds of additional clipped draws. Allow up to
    // half the original viewport, never ratchet on reuse or stream repacking.
    static constexpr std::size_t MaxExtraCommands = 2048;
    constexpr std::size_t GrowthLimit() const noexcept
    {
        return std::clamp(initialCommands/2, std::size_t{1024}, MaxExtraCommands);
    }
    enum Budget : unsigned {
        Commands = 1, Growth = 2, Rows = 4, Words = 8, Tables = 16, Lookups = 32
    };
    std::size_t initialCommands{};
    // Space out attempts when a previous, unrelated burst left a large
    // live suffix. The absolute growth limit is still checked on every save.
    std::size_t nextRepaint{};
    // Exact retained command boundary, including non-TMP draws. Row indices
    // may be shared across this boundary. While tile is detached, a pan
    // records the surviving boundary here until a replay or the next save.
    std::size_t retainedCommands{};
    constexpr std::size_t BurstAllowance() const noexcept
    {
        // Repaints can still reclaim earlier patches. Always leave half the
        // growth allowance before treating a burst as a mandatory redraw.
        const auto limit = GrowthLimit();
        const auto growth = retainedCommands > initialCommands ? retainedCommands - initialCommands : 0;
        return limit - (std::min)(limit / 2, growth);
    }
    std::size_t forwarded{}, publishedPrefix{};
    // The leading TMPs from the last confirmed mapping can be attached
    // together. They are not forwarded or publishable while detached.
    std::size_t detachedTiles{};
    // Number of leading commands classified for a possible pan, never
    // reusable past an edit, replacement or a new background copy.
    std::size_t plannedTiles{};
    // During the native move this covers source ordinals (including holes).
    // Commit converts it to a dense output count. Any subsequent edit can
    // only shorten the certified command prefix before a visible copy.
    std::size_t recordedTiles{};
    // Saved by the same tile -> composite pass as forwarded. Subsequent
    // edits can only shorten that prefix until the next copy.
    std::size_t firstResolvedWater = SIZE_MAX, firstResolvedTile = SIZE_MAX;
    std::size_t Reusable_Commands(bool replayedSun, bool worldPass = false) const noexcept
    {
        // Only the suffix with CPU-resolved tiles can reference transient
        // shadow rows. Water alone does not invalidate cached land commands.
        return replayedSun ? (std::min)(forwarded, worldPass ? firstResolvedTile : firstResolvedWater) : forwarded;
    }

    void Changed_From(std::size_t first)
    {
        if (forwarded > first) forwarded = first;
        if (detachedTiles > first) detachedTiles = first;
        if (plannedTiles > first) plannedTiles = first;
        if (recordedTiles > first) recordedTiles = first;
        if (publishedPrefix > first) publishedPrefix = first;
    }
    std::uint64_t id{}, tableStream{};

    TerrainStreamPrefix Prefix() const
    {
        if (!tile) return {};
        TerrainStreamPrefix result{id, unsigned(rows), unsigned(bytes), unsigned(tables)};
        result.tableStream = tableStream;
        return result;
    }

    template<class Pending>
    bool Mapped(const Pending& pending) const
    {
        // The tile capture already verified both pointers. Other blitters
        // may use an unrelated ring position even when their bounds fit.
        const auto& command = pending.command;
        if (Is_Terrain(command.mode)) return true;
        const auto maps = [&](const auto& buffer, RasterBufferAddress first, const unsigned short* data, int pitch) {
            const auto& b = buffer.Get_Bounds();
            return pitch == b.Width && command.x <= pitch - command.width &&
                reinterpret_cast<RasterBufferAddress>(data) == buffer.Wrap_Overflow(first +
                    (std::size_t(command.y - b.Y) * pitch + command.x) * sizeof(unsigned short));
        };
        if (command.mode == SceneRasterMode::DepthClear)
            return pending.target.depth && maps(*depth, firstZ, pending.target.depth, pending.target.depthStride);
        if (!pending.target.pixels || !pending.target.alpha || !pending.target.depth || pending.voxel || Is_Warp(command.mode))
            return false;
        return maps(*depth, firstZ, pending.target.depth, pending.target.depthStride) &&
            maps(*alpha, firstA, pending.target.alpha, pending.target.alphaStride);
    }

    bool Same_Mapping(const Surface* currentComposite, const Rect& viewport) const
    {
        return composite == currentComposite && view == viewport &&
            depth && depth == DepthBuffer && alpha && alpha == AlphaBuffer &&
            scroll == depth->Get_Scroll() && firstZ == DepthBuffer->Get_Buffer_Offset({0, 0}) &&
            firstA == Shroud_Offset(*AlphaBuffer, {0, 0}, 1, 1, true);
    }

    bool Matches(const Surface* currentTile, const Surface* currentComposite, const Rect& viewport) const
    {
        return tile && tile == currentTile && Same_Mapping(currentComposite, viewport);
    }

    template<class Stream>
    unsigned Pressure(const Stream& stream) const
    {
        return (stream.pending.size() > (1u << 18) ? Commands : 0u) |
            (id && stream.pending.size() > initialCommands + GrowthLimit() ? Growth : 0u) |
            (stream.rows.size() > MaxRows ? Rows : 0u) |
            (stream.bytes.size() > MaxWords ? Words : 0u) |
            (stream.tables.size() > MaxTables ? Tables : 0u) |
            (stream.lookups.size() > MaxLookups ? Lookups : 0u);
    }

    void New_Stream(bool keepTables = false)
    {
        // Published snapshots and device buffers may still hold the old offsets.
        static std::uint64_t next = 0;
        if (++next == 0) ++next;
        if (!keepTables || !id) tableStream = 0;
        else if (!tableStream) tableStream = id;
        id = next;
        Changed_From(0);
    }

    void Bind_Rings()
    {
        depth = DepthBuffer;
        alpha = AlphaBuffer;
        scroll = depth->Get_Scroll();
        firstZ = DepthBuffer->Get_Buffer_Offset({0, 0});
        firstA = Shroud_Offset(*AlphaBuffer, {0, 0}, 1, 1, true);
    }

    template<class Stream>
    void Save(const Stream& stream, const Surface* source, const Surface* dest, const Rect& area)
    {
        plannedTiles = 0;
        if (Pressure(stream)) {
            tile = nullptr;
            return;
        }
        tile = source;
        composite = dest;
        retainedCommands = stream.pending.size();
        if (!id) {
            initialCommands = stream.pending.size();
            New_Stream();
        }
        Bind_Rings();
        view = area;
        rows = stream.rows.size();
        bytes = stream.bytes.size();
        tables = stream.tables.size();
        lookups = stream.lookups.size();
    }
};

} // namespace YR::Display
