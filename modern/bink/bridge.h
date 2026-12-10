// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "protocol.h"

namespace LegacyBink {

BinkInfo* Open(HANDLE file, std::uint64_t offset, HWND audioWindow);
void BinkClose(BinkInfo* movie);
void BinkSetVolume(BinkInfo* movie, int volume);
void BinkPause(BinkInfo* movie, int pause);
void BinkGoto(BinkInfo* movie, unsigned int frame, int flags);
int BinkWait(BinkInfo* movie);
void BinkDoFrame(BinkInfo* movie);
void BinkNextFrame(BinkInfo* movie);
const char* BinkGetError();
const unsigned char* Frame_Pixels(BinkInfo* movie, std::uint32_t format);

} // namespace LegacyBink
