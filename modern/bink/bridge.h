// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bink_info.h"

#include <cstdint>
#include <memory>

class FileClass;

namespace LegacyBink {

constexpr std::uint32_t bgr32 = 3;
constexpr std::uint32_t rgb555 = 9;
constexpr std::uint32_t rgb565 = 10;

BinkInfo* Open(std::unique_ptr<FileClass> file, bool audioEnabled);
void BinkClose(BinkInfo* movie);
void BinkSetVolume(BinkInfo* movie, int volume);
void BinkPause(BinkInfo* movie, int pause);
void BinkGoto(BinkInfo* movie, unsigned int frame);
bool BinkAtEnd(BinkInfo* movie);
int BinkWait(BinkInfo* movie);
bool BinkDoFrame(BinkInfo* movie);
void BinkNextFrame(BinkInfo* movie);
const char* BinkGetError();
const unsigned char* Frame_Pixels(BinkInfo* movie, std::uint32_t format, int& pitch);

} // namespace LegacyBink
