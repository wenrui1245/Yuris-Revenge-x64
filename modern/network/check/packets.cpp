// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "session.h"
#include "network/compressed_events.h"
#include "network/protocol.h"
#include "packets.h"
#include <type_traits>

// session.h instantiates an unused vector of Wstring. The fixture never
// constructs game-shell strings; fail if that boundary is crossed.
Wstring::~Wstring() { std::abort(); }

static_assert(std::is_same_v<decltype(SerialPacketType::ID), unsigned char>);

PacketBytes JoinPacket(bool currentVersion)
{
    GlobalPacketType packet{};
    packet.Command = NET_QUERY_JOIN;
    std::strcpy(packet.Name, "local-fixture");
    packet.PlayerInfo.MinVersion = packet.PlayerInfo.MaxVersion = currentVersion ? Channel_Version() : 1001;
    auto first = reinterpret_cast<const std::uint8_t *>(&packet);
    // The global channel transmits the active command, not the entire union.
    return {first, first + offsetof(GlobalPacketType, PlayerInfo) + sizeof(packet.PlayerInfo)};
}

bool AcceptJoin(const PacketBytes &bytes)
{
    auto expected = JoinPacket(true);
    if (bytes.size() != expected.size()) return false;
    GlobalPacketType packet{};
    std::memcpy(&packet, bytes.data(), bytes.size());
    return packet.Command == NET_QUERY_JOIN && packet.PlayerInfo.MinVersion <= Channel_Version() &&
        packet.PlayerInfo.MaxVersion >= Channel_Version();
}

PacketBytes EventPacketBytes()
{
    EventClass event{};
    event.Type = EventClass::FRAMEINFO;
    event.ID = 1;
    event.Frame = 12345;
    PacketBytes bytes(sizeof(event));
    EventPacket::Store_Header(bytes.data(), event);
    return bytes;
}

bool AcceptEvents(const PacketBytes &bytes)
{
    std::vector<NetworkEvents::Decoded> decoded;
    return NetworkEvents::Decode_Uncompressed(bytes, decoded) && decoded.size() == 1 &&
        decoded[0].event.Type == EventClass::FRAMEINFO && decoded[0].event.Frame == 12345 && decoded[0].event.ID == 1;
}
