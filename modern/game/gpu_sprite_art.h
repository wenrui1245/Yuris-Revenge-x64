// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "game/gpu_sprite_batch.h"
#include "game/gpu_terrain_history.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace YR::Display::SpriteDetail {

// Only hints into the producer's existing arrays. No SHP, palette or
// destination pointers survive capture. Rows refer to absolute byte offsets
// in both software replay and the immutable scene sent to the device.
class SpriteArtCache {
    struct Hint {
        unsigned key{}, first{};
    };
    std::array<Hint, 512> images{};
    std::array<Hint, 2048> poses{};
    std::uint64_t sampled{};
    std::size_t keepRows{}, keepWords{};
    bool sealed{};

public:
    struct Lookup {
        unsigned image{}, pose{};
        explicit operator bool() const noexcept { return image != 0; }
    };

    static Lookup Find(const SpriteDraw& sprite, const TerrainHistory& terrain) noexcept
    {
        const auto& view = sprite.view;
        if (!terrain.tile || !terrain.id || sprite.target.dest != terrain.composite ||
            sprite.input.zShape || view.indexStride || view.height < 8 || Is_Warp(view.mode)) return {};
        // Changing the address can cost a miss, but reusing an address or
        // colliding in either table never proves anything about the contents.
        const auto address = reinterpret_cast<std::uintptr_t>(sprite.input.encoded);
        const auto hash = (address ^ (terrain.id << 19) ^ unsigned(view.height)) * 0x9e3779b97f4a7c15ull;
        const unsigned image = unsigned(hash >> 32) | 0x80000000u;
        const auto pose = image ^ (unsigned(view.depth.z) * 0x9e3779b9u) ^
            (unsigned(view.leadSkip) * 0x85ebca6bu);
        return {image, pose | 0x80000000u};
    }

    bool Bind(Lookup lookup, const SpriteDraw& sprite, std::vector<SpriteRasterRow>& rows,
        const std::vector<unsigned>& bytes, unsigned& first) const
    {
        auto hint = poses[lookup.pose % poses.size()];
        const auto count = unsigned(sprite.view.height);
        if (hint.key != lookup.pose || std::size_t(hint.first) + count > rows.size()) {
            hint = images[lookup.image % images.size()];
            if (hint.key != lookup.image || std::size_t(hint.first) + count > rows.size()) return false;
        }
        const auto* source = sprite.input.encoded;
        const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
        auto depth = sprite.view.depth;
        bool identical = true;
        // A shorter, freshly substituted frame can end before the previous
        // payload did. Verify each live header before touching its own bytes.
        for (unsigned i = 0; i < count; ++i) {
            const auto& row = rows[hint.first + i];
            const unsigned size = source[0] | (unsigned(source[1]) << 8);
            if (size < 3 || row.rleSize != size - 2 || row.depthOffset != SpriteRasterRow::FlatDepth ||
                row.firstColumn || row.pixelCount || std::size_t(row.rleOffset) + row.rleSize > bytes.size() * 4 ||
                std::memcmp(source + 2, data + row.rleOffset, row.rleSize)) return false;
            identical &= row.baseZ == depth.z && row.leadSkip == sprite.view.leadSkip;
            source += size;
            depth.Advance();
        }
        if (identical) {
            first = hint.first;
        } else {
            // Distinct depth phases or left clips only need new descriptors.
            // Keep the bytes shared, even for two instances in the same tick.
            depth = sprite.view.depth;
            for (unsigned i = 0; i < count; ++i) {
                auto row = rows[hint.first + i];
                row.baseZ = depth.z;
                row.leadSkip = sprite.view.leadSkip;
                rows.push_back(row);
                depth.Advance();
            }
        }
        return true;
    }

    void Commit(Lookup lookup, unsigned first, bool reused, const TerrainHistory& terrain,
        std::size_t rows, std::size_t words) noexcept
    {
        images[lookup.image % images.size()] = {lookup.image, first};
        poses[lookup.pose % poses.size()] = {lookup.pose, first};
        if (sampled != terrain.id) {
            sampled = terrain.id;
            keepRows = keepWords = 0;
            sealed = false;
        }
        // Only the first foreground with repeated art may extend this stream.
        // Cap both arrays, leave room for edits, and never pin later animation
        // frames. Normal packing can reclaim all unreferenced art at once.
        if (!sealed && reused && rows <= terrain.rows + TerrainHistory::MaxRows / 16 &&
            words <= terrain.bytes + TerrainHistory::MaxWords / 16 &&
            rows <= TerrainHistory::MaxRows && words <= TerrainHistory::MaxWords) {
            keepRows = rows;
            keepWords = words;
        }
    }

    void Retain(TerrainHistory& terrain, std::size_t rows, std::size_t words) noexcept
    {
        // Extend only at the next valid background reuse. No previous
        // publication promised those slots, so each device uploads them
        // once before it can claim the longer immutable prefix.
        // A quiet first frame may contain no duplicate. Do not spend
        // the one extension until a repeat actually supplied a candidate.
        if (sampled != terrain.id || sealed || !keepRows) return;
        sealed = true;
        if (keepRows > terrain.rows && keepRows <= rows && keepWords >= terrain.bytes && keepWords <= words) {
            terrain.rows = keepRows;
            terrain.bytes = keepWords;
        }
    }
};

} // namespace YR::Display::SpriteDetail
