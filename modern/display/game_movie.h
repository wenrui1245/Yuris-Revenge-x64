// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

struct BinkInfo;

namespace YR::Display {

// Calls are synchronous on the game window thread. The decoder owns the
// identity until Unregister, and the renderer never retains decoder planes.
void Register_Menu_Movie(BinkInfo* movie) noexcept;
bool Try_Upload_Menu_Movie(BinkInfo* movie, int x, int y);

// Only the blocking, subtitle-free window player owns this layer. Menu
// animation can remain registered while the player pumps window messages.
void Register_Fullscreen_Movie(BinkInfo* movie) noexcept;
bool Try_Upload_Fullscreen_Movie(BinkInfo* movie, int x, int y);
void Discard_Fullscreen_Frame(BinkInfo* movie) noexcept;
void Unregister_Movie(BinkInfo* movie) noexcept;

// Called outside the surface locks after device loss. Reuse the decoded
// image, including the player's RGB565 fallback, without advancing playback.
bool Repaint_Fullscreen_Frame(BinkInfo* movie, int x, int y);

} // namespace YR::Display
