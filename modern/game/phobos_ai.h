// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
class HouseClass;
class ScriptTypeClass;
namespace YR::AI {
HouseClass *Closest_Enemy(HouseClass const &owner);
bool Requires_Target_Reachability(ScriptTypeClass const *script);
}
