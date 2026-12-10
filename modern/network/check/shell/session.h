// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ipxaddr.h"
#include "vector.h"
// Only the surrounding game shell is substituted. Transport, addresses,
// connection queues, packet layouts, CRC validation and event codecs are real.
struct FixturePlayer { IPXAddressClass Address; struct { int ID; } Player; };
struct FixtureSession {
    int Type = 0;
    bool ViaPacketRouter = false;
    IPXAddressClass PacketRouterAddressTranslate;
    IPXAddressClass PacketRouterAddress;
    unsigned short PacketRouterPort = 0;
    unsigned short Player_Port(int) { return 0; }
    DynamicVectorClass<FixturePlayer *> Players;
};
extern FixtureSession NetworkFixtureSession;
#define Session NetworkFixtureSession
// GAME_INTERNET's value is only used to disable router forwarding here.
#define GAME_INTERNET 4
#define GAME_IPX 3
