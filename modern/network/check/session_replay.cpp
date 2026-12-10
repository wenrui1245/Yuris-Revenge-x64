// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "session.h"
#include "crc.h"
#include "network/compressed_events.h"
#include "network/protocol.h"
#include <array>
#include <cstdio>
#include <cstdlib>

// session.h generates a destructor reference for a game-shell string vector
// that this fixture never creates.
Wstring::~Wstring() { delete[] str; }

namespace {
using Bytes = std::vector<std::uint8_t>;
using LobbyRecord = std::array<std::uint8_t, sizeof(GlobalPacketType)>;
constexpr unsigned Host = 0, Guest = 1;
constexpr unsigned LobbyVersion = 0x20000;
constexpr int VersionRejection = 6;

void Require(bool condition, const char *step)
{
    if (!condition) {
        std::fprintf(stderr, "offline session replay: %s\n", step);
        std::exit(1);
    }
}

LobbyRecord StoreLobby(const GlobalPacketType &packet)
{
    LobbyRecord bytes;
    std::memcpy(bytes.data(), &packet, bytes.size());
    return bytes;
}

GlobalPacketType ReadLobby(const LobbyRecord &bytes)
{
    GlobalPacketType packet;
    std::memcpy(&packet, bytes.data(), bytes.size());
    return packet;
}

LobbyRecord Join(unsigned build)
{
    GlobalPacketType packet{};
    packet.Command = NET_QUERY_JOIN;
    std::strcpy(packet.Name, "Fixture guest");
    packet.PlayerInfo.MinVersion = LobbyVersion;
    packet.PlayerInfo.MaxVersion = LobbyVersion;
    packet.PlayerInfo.BuildNumber = build;
    return StoreLobby(packet);
}

LobbyRecord Reply(const LobbyRecord &record)
{
    const auto join = ReadLobby(record);
    Require(join.Command == NET_QUERY_JOIN && join.PlayerInfo.MinVersion == LobbyVersion &&
        join.PlayerInfo.MaxVersion == LobbyVersion, "join keeps the independent lobby version range");

    GlobalPacketType response{};
    if (NetworkProtocol::Matches_Build(join.PlayerInfo.BuildNumber)) {
        response.Command = NET_CONFIRM_JOIN;
        response.PlayerInfo.Slot = Guest;
    } else {
        response.Command = NET_REJECT_JOIN;
        response.Reject.Why = VersionRejection;
    }
    return StoreLobby(response);
}

using EventPair = std::array<EventClass, 2>;
constexpr auto CommandLengths = [] {
    std::array<unsigned char, EventClass::LAST_EVENT> lengths{};
    lengths[EventClass::GAMESPEED] = 4;
    lengths[EventClass::RESPONSE_TIME] = 1;
    return lengths;
}();

EventPair FrameInput(int frame, unsigned player, unsigned summary, unsigned char command, int value)
{
    EventPair input;
    std::memset(input.data(), 0, sizeof(input));
    input[0].Type = EventClass::FRAMEINFO;
    input[0].ID = static_cast<char>(player);
    input[0].Frame = frame;
    input[0].Data.FrameInfo.CRC = summary;
    input[0].Data.FrameInfo.CommandCount = 1;
    input[0].Data.FrameInfo.Delay = 2;
    input[1].Type = command;
    input[1].ID = input[0].ID;
    input[1].Frame = frame;
    if (command == EventClass::GAMESPEED) input[1].Data.General.Value = value;
    else input[1].Data.FrameInfo.Delay = static_cast<unsigned char>(value);
    return input;
}

Bytes Encode(const EventPair &events, bool compressed)
{
    if (!compressed) {
        Bytes bytes(sizeof(EventClass) * events.size());
        for (std::size_t i = 0; i < events.size(); ++i)
            EventPacket::Store_Header(bytes.data() + i * sizeof(EventClass), events[i]);
        return bytes;
    }
    const auto *header = reinterpret_cast<const std::uint8_t *>(&events[0]);
    constexpr std::size_t HeaderSize = offsetof(EventClass, Data) + sizeof(events[0].Data.FrameInfo);
    Bytes bytes(header, header + HeaderSize);
    const auto &command = events[1];
    bytes.push_back(command.Type);
    if (command.Type == EventClass::GAMESPEED) {
        const auto *value = reinterpret_cast<const std::uint8_t *>(&command.Data.General);
        bytes.insert(bytes.end(), value, value + sizeof(command.Data.General));
    } else {
        bytes.push_back(command.Data.FrameInfo.Delay);
    }
    return bytes;
}

// Both instances hold their own roster, queue and frame state. This models the
// replay boundary before world updates, without invoking the game's lobby UI.
struct LocalSession {
    enum class GuestState { Absent, Joined, Ready };

    explicit LocalSession(unsigned scenario) : scenarioCrc(scenario) {}

    bool ApplyLobby(const LobbyRecord &record)
    {
        const auto packet = ReadLobby(record);
        switch (packet.Command) {
        case NET_CONFIRM_JOIN:
            if (guest != GuestState::Absent || packet.PlayerInfo.Slot != Guest) return false;
            guest = GuestState::Joined;
            return true;
        case NET_REJECT_JOIN:
            return guest == GuestState::Absent && packet.Reject.Why == VersionRejection;
        case NET_READY_TO_GO:
            if (guest != GuestState::Joined) return false;
            guest = GuestState::Ready;
            return true;
        case NET_SIGN_OFF:
            if (guest != GuestState::Ready) return false;
            guest = GuestState::Absent;
            response[Guest] = 0;
            return true;
        default:
            return false;
        }
    }

    unsigned Summary() const
    {
        // Hash fixed-width values only, in their canonical slot order.
        std::array<std::uint32_t, 8> words{
            scenarioCrc, static_cast<unsigned>(frame), static_cast<unsigned>(guest),
            static_cast<unsigned>(speed), response[Host], response[Guest], commands, frameHeaders
        };
        return CRC::Memory(reinterpret_cast<unsigned char *>(words.data()), sizeof(words));
    }

    void QueueInput(const Bytes &bytes, bool compressed)
    {
        std::vector<NetworkEvents::Decoded> decoded;
        const bool decodedOk = compressed
            ? NetworkEvents::Decode(bytes, CommandLengths, cache, decoded)
            : NetworkEvents::Decode_Uncompressed(bytes, decoded);
        Require(decodedOk && decoded.size() == 2, "decode one frame report and its normal command");
        Require(NetworkEvents::Enqueue(decoded, queue) == 2, "enqueue decoded frame and command");
    }

    void ApplyFrame()
    {
        const auto previous = Summary();
        const unsigned players = guest == GuestState::Ready ? 2 : 1;
        Require(queue.Count == static_cast<int>(players * 2), "all active players supplied a frame");
        std::array<const EventClass *, 2> command{};
        for (int i = 0; i < queue.Count; i += 2) {
            const auto &header = queue[i];
            const auto &event = queue[i + 1];
            Require(header.Type == EventClass::FRAMEINFO && header.Frame == frame + 1 &&
                header.Data.FrameInfo.CRC == previous && header.Data.FrameInfo.CommandCount == 1 &&
                header.Data.FrameInfo.Delay == 2, "frame report matches the previous state");
            Require(header.ID >= 0 && static_cast<unsigned>(header.ID) < players &&
                event.ID == header.ID && event.Frame == header.Frame &&
                !event.IsExecuted && !command[header.ID], "frame command belongs to one active slot");
            command[header.ID] = &event;
        }
        for (unsigned player = 0; player < players; ++player) {
            const auto &event = *command[player];
            if (event.Type == EventClass::GAMESPEED && player == Host) {
                speed = event.Data.General.Value;
            } else {
                Require(event.Type == EventClass::RESPONSE_TIME, "apply ordinary timing command");
                response[player] = event.Data.FrameInfo.Delay;
            }
        }
        commands += players;
        frameHeaders += players;
        ++frame;
        while (queue.Count) queue.Next();
    }

    const unsigned scenarioCrc;
    GuestState guest = GuestState::Absent;
    int frame = 0;
    int speed = 3;
    std::array<unsigned, 2> response{};
    unsigned commands = 0;
    unsigned frameHeaders = 0;
    NetworkEvents::Cache cache;
    QueueClass<EventClass, 8> queue;
};

void ApplyBoth(LocalSession &host, LocalSession &guest, const LobbyRecord &record)
{
    Require(host.ApplyLobby(record) && guest.ApplyLobby(record), "apply normal lobby transition");
    Require(host.Summary() == guest.Summary(), "both rosters agree after the lobby transition");
}

void Transition(LocalSession &host, LocalSession &guest, NetCommandType command)
{
    GlobalPacketType packet{};
    packet.Command = command;
    ApplyBoth(host, guest, StoreLobby(packet));
}

void ReplayFrame(LocalSession &host, LocalSession &guest, unsigned char command, int value, int guestResponse = 0)
{
    const bool hasGuest = host.guest == LocalSession::GuestState::Ready;
    auto hostInput = FrameInput(host.frame + 1, Host, host.Summary(), command, value);
    auto guestInput = FrameInput(guest.frame + 1, Guest, guest.Summary(), EventClass::RESPONSE_TIME, guestResponse);

    // Vary codec and arrival order while applying the same ordered frame.
    host.QueueInput(Encode(hostInput, false), false);
    if (hasGuest) {
        host.QueueInput(Encode(guestInput, false), false);
        guest.QueueInput(Encode(guestInput, true), true);
    }
    guest.QueueInput(Encode(hostInput, true), true);
    host.ApplyFrame();
    guest.ApplyFrame();
    Require(host.Summary() == guest.Summary(), "independent frame summaries agree");
}
}

int main()
{
    static_assert(sizeof(void *) == 8 && sizeof(GlobalPacketType) == 455);
    unsigned char scenario[] = "[Basic]\nName=Offline replay\n";
    const auto scenarioCrc = CRC::Memory(scenario, sizeof(scenario) - 1);
    LocalSession host(scenarioCrc), guest(scenarioCrc);
    const unsigned build = Channel_Version();
    const auto start = host.Summary();

    ApplyBoth(host, guest, Reply(Join(build + 1)));
    Require(guest.guest == LocalSession::GuestState::Absent && host.Summary() == start,
        "another x64 build is rejected without reserving a slot");
    ApplyBoth(host, guest, Reply(Join(build)));
    Require(guest.guest == LocalSession::GuestState::Joined, "matching build confirms guest slot");
    Transition(host, guest, NET_READY_TO_GO);
    ReplayFrame(host, guest, EventClass::GAMESPEED, 5, 3);
    ReplayFrame(host, guest, EventClass::RESPONSE_TIME, 4, 7);
    Require(guest.speed == 5 && guest.response == std::array<unsigned, 2>{4, 7},
        "initial replay applies both players' expected values");

    Transition(host, guest, NET_SIGN_OFF);
    Require(guest.guest == LocalSession::GuestState::Absent && guest.response[Guest] == 0,
        "sign-off releases the guest slot and its timing");
    ReplayFrame(host, guest, EventClass::GAMESPEED, 4);
    Require(host.commands == 5 && host.response[Guest] == 0, "solo frame excludes the departed slot");

    ApplyBoth(host, guest, Reply(Join(build)));
    Transition(host, guest, NET_READY_TO_GO);
    ReplayFrame(host, guest, EventClass::RESPONSE_TIME, 6, 2);
    Require(guest.frame == 4 && guest.speed == 4 && guest.commands == 7 && guest.frameHeaders == 7 &&
        guest.response == std::array<unsigned, 2>{6, 2}, "rejoin resumes with the expected new timing and frame count");
    std::printf("x64 offline session replay: 4 frames, 7 commands, summary %08x\n", guest.Summary());
}
