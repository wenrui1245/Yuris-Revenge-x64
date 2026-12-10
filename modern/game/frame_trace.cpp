// SPDX-License-Identifier: GPL-3.0-or-later
#include "frame_trace.h"

namespace GameTrace {

void FrameWriter::Add(std::uint32_t value)
{
    for (unsigned byte = 0; byte < 4; ++byte) {
        hash = (hash ^ ((value >> (8 * byte)) & 0xff)) * UINT64_C(1099511628211);
    }
}

bool FrameWriter::Begin(const FrameState& frame)
{
    if (!output || active) return false;
    hash = UINT64_C(14695981039346656037);
    expected = frame.objectCount;
    written = 0;
    Add(1); // Schema version.
    Add(static_cast<std::uint32_t>(frame.frame));
    Add(frame.scenarioCrc);
    Add(static_cast<std::uint32_t>(frame.randomState));
    Add(static_cast<std::uint32_t>(frame.randomState >> 32));
    Add(frame.objectCount);
    active = std::fprintf(output, "F1 %d %08x %016llx %u\n", frame.frame,
        frame.scenarioCrc, frame.randomState, frame.objectCount) >= 0;
    return active;
}

bool FrameWriter::Object(const ObjectState& object)
{
    if (!active || written >= expected) return false;
    Add(static_cast<std::uint32_t>(object.id));
    Add(static_cast<std::uint32_t>(object.type));
    Add(static_cast<std::uint32_t>(object.owner));
    Add(static_cast<std::uint32_t>(object.x));
    Add(static_cast<std::uint32_t>(object.y));
    Add(static_cast<std::uint32_t>(object.z));
    Add(static_cast<std::uint32_t>(object.health));
    Add(object.flags);
    active = std::fprintf(output, "O %u %d %d %d %d %d %d %d %08x\n", written,
        object.id, object.type, object.owner, object.x, object.y, object.z,
        object.health, object.flags) >= 0;
    if (active) ++written;
    return active;
}

bool FrameWriter::End()
{
    if (!active || written != expected) return false;
    active = false;
    return std::fprintf(output, "E %016llx\n", hash) >= 0 && std::fflush(output) == 0;
}

} // namespace GameTrace
