// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "event.h"
#include <cstddef>
#include <cstdint>
#include <span>

namespace EventPacket {
static_assert(sizeof(void*) == 8);
static_assert(sizeof(xTargetClass) == 5);
static_assert(offsetof(EventClass, Data) == 7 && sizeof(EventClass) == 111);

inline void Store_Header(void *destination, const EventClass &event)
{
	EventClass wire = event;
	if (wire.Type == EventClass::ADDPLAYER) {
		std::memset(&wire.Data, 0, sizeof(wire.Data));
		wire.Data.Variable.Size = event.Data.Variable.Size;
	}
	std::memcpy(destination, &wire, sizeof(wire));
}

inline bool Read(std::span<const std::uint8_t> &input, EventClass &event,
	std::span<const std::uint8_t> &payload)
{
	if (input.size() < sizeof(event)) return false;
	std::memcpy(&event, input.data(), sizeof(event));
	if (event.Type >= EventClass::LAST_EVENT) return false;
	std::size_t size = event.Type == EventClass::ADDPLAYER ? event.Data.Variable.Size : 0;
	if (size > input.size() - sizeof(event)) return false;
	payload = input.subspan(sizeof(event), size);
	if (event.Type == EventClass::ADDPLAYER) event.Data.Variable.Pointer = nullptr;
	input = input.subspan(sizeof(event) + size);
	return true;
}

inline bool Validate(std::span<const std::uint8_t> input)
{
	EventClass event;
	std::span<const std::uint8_t> payload;
	while (!input.empty()) {
		if (!Read(input, event, payload)) return false;
	}
	return true;
}
}
