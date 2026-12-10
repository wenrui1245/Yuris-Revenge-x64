// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "connect.h"
#include "ipxgconn.h"
#include "wspudp.h"
#include "wspipx.h"
#include <type_traits>
#include "stimer.h"
#include "timer.h"
#include "network/packet_bounds.h"
#include <array>
#include <cstdio>
#include <cstdlib>

int SystemTimerClass::operator()() const { return 0; }
SystemTimerClass::operator int() const { return 0; }
TTimerClass<SystemTimerClass> TickCount;
void Check(bool result) { if (!result) { std::puts("transport bounds failed"); std::exit(1); } }
int main() {
    static_assert(sizeof(void*) == 8 && sizeof(CommHeaderType) == 14 && sizeof(GlobalHeaderType) == 16);
    static_assert(std::is_same_v<decltype(&WinsockInterfaceClass::Message_Handler), int (WinsockInterfaceClass::*)(HWND, UINT, WPARAM, LPARAM)>);
    static_assert(std::is_same_v<decltype(&UDPInterfaceClass::Message_Handler), int (UDPInterfaceClass::*)(HWND, UINT, WPARAM, LPARAM)>);
    static_assert(std::is_same_v<decltype(&IPXInterfaceClass::Message_Handler), int (IPXInterfaceClass::*)(HWND, UINT, WPARAM, LPARAM)>);
    std::array<char, 64> bytes{};
    for (int size = -1; size < 14; ++size) Check(!NetworkPacket::Receive<CommHeaderType>(bytes.data(), size, bytes.size()));
    Check(NetworkPacket::Receive<CommHeaderType>(bytes.data(), 14, bytes.size()));
    Check(!NetworkPacket::Receive<GlobalHeaderType>(bytes.data(), 15, bytes.size()));
    Check(NetworkPacket::Receive<GlobalHeaderType>(bytes.data(), 16, bytes.size()));
    bytes[2] = 3; Check(!NetworkPacket::Receive<CommHeaderType>(bytes.data(), 14, bytes.size())); bytes[2] = 0;
    Check(NetworkPacket::Payload(bytes.data(), 50, 64, 14));
    Check(!NetworkPacket::Payload(bytes.data(), 51, 64, 14));
    Check(!NetworkPacket::Payload(bytes.data(), -1, 64, 14));
    Check(!NetworkPacket::Payload(bytes.data(), 0, 13, 14));
    CommBufferClass queue(4, 4, 64, 4);
    for (int size : {-1, 65, 0x7fffffff}) {
        Check(!queue.Queue_Send(bytes.data(), size) && !queue.Queue_Receive(bytes.data(), size));
        Check(queue.Num_Send() == 0 && queue.Num_Receive() == 0);
    }
    Check(!queue.Queue_Send(nullptr, 1) && !queue.Queue_Receive(nullptr, 1));
    Check(!queue.Queue_Send(bytes.data(), 2, bytes.data(), 5));
    Check(!queue.Queue_Receive(bytes.data(), 2, nullptr, 4));
    bytes[0] = 42;
    Check(queue.Queue_Send(bytes.data(), 64, bytes.data(), 4));
    Check(queue.Queue_Receive(bytes.data(), 64, bytes.data(), 4));
    Check(queue.Get_Send(0)->Buffer[0] == 42 && queue.Get_Send(0)->ExtraLen == 4);
    Check(queue.Get_Receive(0)->Buffer[0] == 42 && queue.Get_Receive(0)->BufLen == 64);
    std::puts("x64 transport: fixed headers, header-inclusive capacity and actual queue bounds passed");
}
