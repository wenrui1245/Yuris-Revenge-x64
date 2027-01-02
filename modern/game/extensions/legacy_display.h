// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <climits>
namespace LegacyDisplay {
constexpr int ButtonFrame(bool canReload,bool alive,int ammo,int maximum) {
    return canReload && alive && ammo!=maximum ? (ammo ? 6 : 5) : 4;
}
constexpr int RadarX(int origin,bool enabled,bool gdi,int offset) {
    if (!enabled) return origin;
    const auto result=static_cast<long long>(origin)+(offset==INT_MIN ? (gdi ? -3 : -2) : offset);
    return result>INT_MAX || result<INT_MIN ? origin : int(result);
}
}
