// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdlib>
// Router membership requires the running game and is outside this fixture.
inline struct FixtureOwnerTalk { unsigned char Mask_From_ID(int) { std::abort(); } } NetworkFixtureOwnerTalk;
#define OwnerTalk NetworkFixtureOwnerTalk
