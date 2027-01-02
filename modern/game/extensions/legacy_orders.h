// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace LegacyOrders {
constexpr bool AreaOrder(bool enabled,bool human,bool harvester) { return enabled && human && !harvester; }
constexpr int AirOrder(bool human,bool ignore,bool area) { return !human ? 0 : ignore ? -1 : int(area); }
constexpr bool ForceStopped(bool enabled,bool moving) { return enabled && !moving; }
constexpr bool BombAllowed(bool sameOnly,bool same,bool allowedType) { return allowedType && (!sameOnly || same); }
// Mix Hooks.Firing.cpp:107. The comma expression discards MultiWeaponCanFire's
// result. Only the environment filter and final IgnoreNeverUse select a list slot.
template<class Slots,class Valid> int LowSlot(int maxAmmo,int ammo,int threshold,const Slots& slots,
        bool ignoreNeverUse,int single,Valid valid) {
    if (maxAmmo<0 || ammo>threshold) return -1;
    if (ignoreNeverUse) for (int index:slots) if (valid(index)) return index;
    return single>=0 && valid(single) ? single : -1;
}
}
