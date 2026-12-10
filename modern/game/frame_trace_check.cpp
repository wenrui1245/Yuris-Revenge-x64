// SPDX-License-Identifier: GPL-3.0-or-later
#include "frame_trace.h"
#include "random.h"

#include <array>
#include <cstring>
#include <new>
#include <string>

namespace {

bool CheckRandomObservation()
{
    alignas(Random2Class) unsigned char storage[sizeof(Random2Class)];
    std::memset(storage, 0xA5, sizeof(storage));
    auto* observed = new (storage) Random2Class(12345);
    Random2Class control(12345);
    if (observed->Diagnostic_State_Hash() != control.Diagnostic_State_Hash()) return false;
    for (int i = 0; i < 2000; ++i) {
        const auto before = control.Diagnostic_State_Hash();
        // Repeated observation must not change the table, its cursor or output.
        if (observed->Diagnostic_State_Hash() != before
            || observed->Diagnostic_State_Hash() != before
            || (*observed)() != control()
            || (*observed)(-10, 25) != control(-10, 25)) return false;
    }
    observed->unknown_00 = true;
    const auto frozen = observed->Diagnostic_State_Hash();
    if (frozen == control.Diagnostic_State_Hash()) return false;
    for (int i = 0; i < 300; ++i) {
        if ((*observed)() != 0 || observed->Diagnostic_State_Hash() != frozen) return false;
    }
    observed->unknown_00 = false;
    const bool same = observed->Diagnostic_State_Hash() == control.Diagnostic_State_Hash()
        && (*observed)() == control();
    observed->~Random2Class();
    return same;
}

std::string Record(GameTrace::FrameState frame, const std::array<GameTrace::ObjectState, 2>& objects)
{
    std::FILE* file = nullptr;
    if (tmpfile_s(&file) != 0) return {};
    GameTrace::FrameWriter writer(file);
    const bool ok = writer.Begin(frame) && writer.Object(objects[0])
        && writer.Object(objects[1]) && writer.End();
    std::string result;
    if (ok) {
        std::rewind(file);
        char buffer[1024];
        const auto size = std::fread(buffer, 1, sizeof(buffer), file);
        if (!std::ferror(file)) result.assign(buffer, size);
    }
    std::fclose(file);
    return result;
}

bool CheckFrameRecords()
{
    const GameTrace::FrameState frame{123, 0x89abcdef, UINT64_C(0x1122334455667788), 2};
    const std::array<GameTrace::ObjectState, 2> objects{{
        {7, 8, 2, -10, 20, 30, 100, 5}, {9, 4, -1, 0, 1, -5, 0, 2}}};
    const auto record = Record(frame, objects);
    if (record.empty()) return false;
    auto relocated = objects;
    if (record != Record(frame, relocated)) return false;
    relocated[0].health -= 1;
    if (record == Record(frame, relocated)) return false;
    relocated = {objects[1], objects[0]};
    if (record == Record(frame, relocated)) return false;
    auto otherFrame = frame;
    ++otherFrame.randomState;
    if (record == Record(otherFrame, objects)) return false;
    otherFrame = frame;
    otherFrame.objectCount = 1;
    if (!Record(otherFrame, objects).empty()) return false;
    otherFrame.objectCount = 3;
    if (!Record(otherFrame, objects).empty()) return false;
    GameTrace::FrameWriter absent(nullptr);
    if (absent.Begin(frame) || absent.Object(objects[0]) || absent.End()) return false;
    // Explicit field text; addresses and compiler layout cannot enter this record.
    return record == "F1 123 89abcdef 1122334455667788 2\n"
        "O 0 7 8 2 -10 20 30 100 00000005\n"
        "O 1 9 4 -1 0 1 -5 0 00000002\nE 36cfd2d8745afbb4\n";
}

} // namespace

int main()
{
    static_assert(sizeof(void*) == 8);
    if (!CheckRandomObservation() || !CheckFrameRecords()) {
        std::fputs("x64 frame trace or non-mutating RNG observation failed.\n", stderr);
        return 1;
    }
    std::puts("x64 frame trace: stable fields, order, counts and non-mutating RNG observation passed.");
    return 0;
}
