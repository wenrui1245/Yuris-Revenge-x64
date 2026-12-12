// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/gpu_sprite_batch.h"

namespace YR::Display {

// The game advances the cue on a logic tick and can display it zero or more times.
bool Freeze_Chrono(Surface& source, int reservedRows);
void Reset_Chrono();
bool Restore_Chrono(Surface& dest);
bool Set_Chrono_Rotation(float factor, unsigned alpha);
bool Set_Chrono_White();
void Draw_Chrono(Surface& dest, const Rect& tactical);
bool Try_Queue_White_Blend(Surface& dest, int height, unsigned alpha);

} // namespace YR::Display
