// SPDX-License-Identifier: GPL-3.0-or-later

#include "isotileset.h"

static_assert(sizeof(IsoTileSet) == 16);
static_assert(sizeof(IsoTileRecord) == 52 && alignof(IsoTileRecord) == 1);
static_assert(offsetof(IsoTileRecord, Height) == 40 && offsetof(IsoTileRecord, LowColor) == 43);

IsoTileSet const* IsoTileSet::From_File_Data(void const* data, std::size_t size)
{
    if (data == nullptr || size < sizeof(IsoTileSet)) {
        return nullptr;
    }

    const auto* set = static_cast<IsoTileSet const*>(data);
    // IsometricTileTypeClass keeps its map dimensions in bytes.
    if (set->MapWidth <= 0 || set->MapWidth > 255 || set->MapHeight <= 0 || set->MapHeight > 255
        || set->Width <= 0 || set->Width > 60 || set->Height <= 0 || set->Height > 30) {
        return nullptr;
    }

    const auto tableEnd = sizeof(IsoTileSet) + set->Tile_Count() * sizeof(std::uint32_t);
    if (tableEnd > size) {
        return nullptr;
    }

    constexpr std::size_t diamondBytes = 900;
    const auto* bytes = static_cast<unsigned char const*>(data);
    for (int index = 0; index < set->Tile_Count(); ++index) {
        const auto offset = Record_Offset(bytes, index);
        if (offset == 0) {
            continue;
        }
        if (offset < tableEnd || offset > size || size - offset < sizeof(IsoTileRecord) + diamondBytes) {
            return nullptr;
        }

        const auto* record = reinterpret_cast<IsoTileRecord const*>(bytes + offset);
        const auto remaining = size - offset;
        const auto hasPlane = [remaining](int start, std::uint64_t length) {
            return start >= static_cast<int>(sizeof(IsoTileRecord))
                && static_cast<std::size_t>(start) <= remaining && length <= remaining - start;
        };
        if (record->IsHasZData && !hasPlane(record->ZDataOffset, diamondBytes)) {
            return nullptr;
        }
        if (record->IsHasExtraData) {
            if (record->ExtraWidth <= 0 || record->ExtraHeight <= 0) {
                return nullptr;
            }
            const auto extraBytes = static_cast<std::uint64_t>(record->ExtraWidth) * record->ExtraHeight;
            if (!hasPlane(record->ExtraOffset, extraBytes)
                || (record->IsHasZData && !hasPlane(record->ExtraZOffset, extraBytes))) {
                return nullptr;
            }
        }
    }
    return set;
}
