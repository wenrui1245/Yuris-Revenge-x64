// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <vector>
using PacketBytes = std::vector<std::uint8_t>;
PacketBytes JoinPacket(bool currentVersion);
bool AcceptJoin(const PacketBytes &bytes);
PacketBytes EventPacketBytes();
bool AcceptEvents(const PacketBytes &bytes);
