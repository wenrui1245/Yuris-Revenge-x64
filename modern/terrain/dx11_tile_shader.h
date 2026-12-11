// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace YR::Display {

inline constexpr char TerrainPixelHlsl[] = R"(
uint Terrain_Apply_Pixel(uint before, uint color, uint baseZ, uint depthSample, bool writesZ) {
    const uint previousZ = before >> 16u;
    const uint incomingZ = (baseZ + depthSample) & 65535u;
    if (writesZ && incomingZ > previousZ) return before;
    return ((writesZ ? incomingZ : previousZ) << 16u) | (color & 65535u);
}
)";

} // namespace YR::Display
