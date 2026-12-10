// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
class IPXGlobalConnClass;
class IPXConnClass;
struct FixtureManager {
    IPXGlobalConnClass *LobbyChannel = nullptr;
    int Index_Of_Connection(IPXConnClass *) { return -1; }
    int Num_Connections() { return 0; }
    int Connection_ID(int) { return -1; }
};
extern FixtureManager NetworkFixtureManager;
#define IPXManagerClass FixtureManager
#define Ipx NetworkFixtureManager
