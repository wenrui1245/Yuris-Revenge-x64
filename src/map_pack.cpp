// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
#include "game/map_pack.h"
#include "lcw_codec.h"
#include "persistence/lzo_decode.h"
namespace MapPack {
// Validate bounded compression blocks and complete records before map mutation.
// Terrain streams use at most 8192 output bytes per compression block.
bool Decode(std::span<const std::uint8_t> packed, int format, std::vector<std::uint8_t>& raw) {
    if (format < 1 || format > 5 || packed.empty() || packed.size() > PackedLimit) return false;
    raw.clear();
    if (format == 3) {
        if (packed.size() > RawLimit) return false;
        raw.assign(packed.begin(), packed.end());
    } else {
        std::size_t at = 0;
        while (at < packed.size()) {
            if (packed.size() - at < 4) return false;
            const auto compressed = Word(packed, at), expanded = Word(packed, at + 2);
            at += 4;
            if (!compressed || !expanded || expanded > 8192 ||
                compressed > (format < 3 ? LCW::EncodedCapacity(8192) : 16384) ||
                compressed > packed.size() - at || expanded > RawLimit - raw.size()) return false;
            const auto old = raw.size();
            raw.resize(old + expanded);
            const auto input = packed.subspan(at, compressed);
            const std::span<std::uint8_t> output(raw.data() + old, expanded);
            const auto decoded = format < 3 ? LCW::Decode(input, output) : SaveLZO::Decode(input, output);
            if (decoded != int(expanded)) return false;
            at += compressed;
        }
    }
    if (format == 1) return raw.size() == 128 * 128 * 4;
    const std::size_t record = format == 5 ? 11 : 10;
    std::size_t at = 0, count = 0;
    while (at < raw.size()) {
        if (raw.size() - at < 4) return false;
        // CELL_NONE is {0,0}. Write_Binary_2 appends 100 extra terminators.
        if (Word(raw, at) == 0 && Word(raw, at + 2) == 0) {
            for (; at < raw.size(); ++at) if (raw[at] != 0) return false;
            return true;
        }
        if (raw.size() - at < record || ++count > CellCount) return false;
        at += record;
    }
    // Retail/editor maps may end after their last full record without a marker.
    return count != 0;
}
}

namespace MapPack {
bool Validate(std::span<const std::uint8_t> packed, int format) {
    std::vector<std::uint8_t> raw;
    return Decode(packed, format, raw);
}
}

#endif
