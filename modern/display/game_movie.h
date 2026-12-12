// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

struct BinkInfo;

namespace YR::Display {

// Calls are synchronous on the game window thread. The decoder owns the
// identity until Unregister, and the renderer never retains decoder planes.
void Register_Menu_Movie(BinkInfo* movie) noexcept;
void Unregister_Menu_Movie(BinkInfo* movie) noexcept;
bool Try_Upload_Menu_Movie(BinkInfo* movie, int x, int y);

} // namespace YR::Display
