// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "stance_api.h"
#include <string>
class TechnoClass;
namespace GameExtensions::Modules {
int32_t PostStances(uint32_t type,const YR_StanceOrderV1* orders,int count) noexcept;
}
namespace GameExtensions::Battle {
std::wstring StanceText(int mode,bool on,int count,int displaced);
int AggressiveButton(const TechnoClass&) noexcept;
}
