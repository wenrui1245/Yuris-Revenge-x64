// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <cstdio>

namespace GameTrace {

struct FrameState {
    std::int32_t frame;
    std::uint32_t scenarioCrc;
    std::uint64_t randomState;
    std::uint32_t objectCount;
};

struct ObjectState {
    std::int32_t id, type, owner, x, y, z, health;
    std::uint32_t flags;
};

// A diagnostic subset of state, not the network sync checksum or a save format.
// Objects are recorded in logic-update order so order changes remain visible.
class FrameWriter {
public:
    explicit FrameWriter(std::FILE* output) : output(output) {}
    bool Begin(const FrameState& frame);
    bool Object(const ObjectState& object);
    bool End();
private:
    void Add(std::uint32_t value);
    std::FILE* output;
    std::uint64_t hash = 0;
    std::uint32_t expected = 0, written = 0;
    bool active = false;
};

// Enabled on first use by YR_X64_FRAME_TRACE=<output path>.
void Capture_Frame();

} // namespace GameTrace
