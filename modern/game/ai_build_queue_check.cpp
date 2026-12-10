// SPDX-License-Identifier: GPL-3.0-or-later
#include "ai_build_queue.h"

#include <cstdio>

namespace {

struct BuildingType { int HeapID; };

bool CheckQueueEntries()
{
    constexpr BuildingType first{57};
    constexpr BuildingType last{11};
    const BuildingType* queue[] = {
        &first,
        reinterpret_cast<const BuildingType*>(std::intptr_t{-1}),
        reinterpret_cast<const BuildingType*>(std::intptr_t{-2}),
        reinterpret_cast<const BuildingType*>(std::intptr_t{-3}),
        reinterpret_cast<const BuildingType*>(std::intptr_t{-4}),
        &last,
    };
    const int expected[] = {57, -1, -2, -3, -4, 11};
    for (unsigned i = 0; i < sizeof(expected) / sizeof(*expected); ++i) {
        if (AiBuildQueue::Node_Id(queue[i]) != expected[i]) return false;
    }
    for (std::intptr_t marker = -4; marker < 0; ++marker) {
        // These synthetic addresses share the marker's low dword. An aligned
        // building cannot occupy these addresses, so test classification only.
        const auto low = static_cast<std::uint32_t>(marker);
        const auto address = UINT64_C(0x200000000) | low;
        if (AiBuildQueue::Marker_Id(reinterpret_cast<const void*>(address)) != 0) return false;
    }
    return true;
}

} // namespace

int main()
{
    static_assert(sizeof(void*) == 8);
    if (!CheckQueueEntries()) {
        std::fputs("AI build queue changed a node ID or marker.\n", stderr);
        return 1;
    }
    std::puts("AI build queue preserves marker and building IDs, including high address aliases.");
}
