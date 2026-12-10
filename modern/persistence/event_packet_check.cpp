// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "eventpacket.h"
#include "wolapi/wolapi.h"
#include <ctime>
#include <type_traits>
#include <array>
#include <cstdio>
#include <cstdlib>

void Require(bool result, const char* message)
{
	if (!result) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

int main()
{
	static_assert(sizeof(WOLTime32) == 4 && sizeof(time_t) == 8);
	using ServerTimeCallback = HRESULT (STDMETHODCALLTYPE IChatEvent::*)(HRESULT, WOLTime32);
	static_assert(std::is_same_v<decltype(&IChatEvent::OnServerTime), ServerTimeCallback>);
	std::array<std::uint8_t, 2 * sizeof(EventClass) + 3> bytes{};
	EventClass ordinary;
	std::memset(&ordinary, 0, sizeof(ordinary));
	ordinary.Type = EventClass::FRAMEINFO;
	ordinary.Frame = 123;
	EventPacket::Store_Header(bytes.data(), ordinary);
	EventClass variable;
	std::memset(&variable, 0, sizeof(variable));
	variable.Type = EventClass::ADDPLAYER;
	variable.Data.Variable.Size = 3;
	variable.Data.Variable.Pointer = reinterpret_cast<void*>(0x123456780000ULL);
	EventPacket::Store_Header(bytes.data() + sizeof(EventClass), variable);
	bytes[bytes.size() - 3] = 9;
	bytes[bytes.size() - 2] = 8;
	bytes[bytes.size() - 1] = 7;
	auto alternate = bytes;
	variable.Data.Variable.Pointer = reinterpret_cast<void*>(0x987654320000ULL);
	EventPacket::Store_Header(alternate.data() + sizeof(EventClass), variable);
	Require(bytes == alternate, "wire bytes must not depend on process addresses");
	Require(EventPacket::Validate(bytes), "valid multi-event packet");
	std::span<const std::uint8_t> input(bytes), payload;
	EventClass event;
	Require(EventPacket::Read(input, event, payload) && event.Frame == 123 && payload.empty(), "first event");
	Require(EventPacket::Read(input, event, payload) && payload.size() == 3 && payload[0] == 9 && payload[2] == 7 && !event.Data.Variable.Pointer && input.empty(), "payload offset after previous event");
	for (size_t length = 1; length < bytes.size(); ++length) {
		if (length != sizeof(EventClass)) Require(!EventPacket::Validate(std::span(bytes).first(length)), "reject truncated event or payload");
	}
	bytes[0] = 255;
	Require(!EventPacket::Validate(bytes), "reject unknown event type");
	bytes[0] = EventClass::FRAMEINFO;
	variable.Data.Variable.Size = 0xffffffffU;
	EventPacket::Store_Header(bytes.data() + sizeof(EventClass), variable);
	Require(!EventPacket::Validate(bytes), "reject oversized payload without integer overflow");
	std::puts("x64 event layout, address-free variable header and packet boundaries passed");
}
