// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace AiBuildQueue {

constexpr std::intptr_t FirstMarker = -4;
constexpr std::intptr_t DefenseMarker = -1;

// Queue markers are sign-extended small integers carried in pointer slots.
inline int Marker_Id(const void* entry)
{
    const auto value = reinterpret_cast<std::intptr_t>(entry);
    return value >= FirstMarker && value <= DefenseMarker ? static_cast<int>(value) : 0;
}

template<class BuildingType>
auto Node_Id(const BuildingType* entry) -> decltype(entry->HeapID)
{
    const int marker = Marker_Id(entry);
    return marker ? static_cast<decltype(entry->HeapID)>(marker) : entry->HeapID;
}

} // namespace AiBuildQueue
