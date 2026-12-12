// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

struct BinkInfo;

namespace LegacyBink {

// Borrowed until the next decode, seek or close. Chroma is half resolution.
struct VideoPlanes {
    const std::uint8_t* data[3];
    int pitch[3];
    int width, height;
    bool fullRange;
    std::uint64_t serial;
};

bool Frame_Planes(BinkInfo* info, VideoPlanes& frame) noexcept;

} // namespace LegacyBink
