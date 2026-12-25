// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once

template<class T> class DynamicVectorClass;
class CommandClass;
extern DynamicVectorClass<CommandClass const*> AllCommands;
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
#include "game/hotkey_bindings.h"
extern YR::Input::Bindings<CommandClass> HotkeyCommands;
#else
template<class INDEX,class T> class IndexClass;
extern IndexClass<int,CommandClass const*> HotkeyCommands;
#endif
