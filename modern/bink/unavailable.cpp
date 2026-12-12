// SPDX-License-Identifier: GPL-3.0-or-later
#include "bridge.h"
#include "video_planes.h"
#include "wwfile.h"

namespace LegacyBink {

BinkInfo* Open(std::unique_ptr<FileClass>, bool)
{
    return nullptr;
}

const char* BinkGetError()
{
    return "Bink playback is unavailable in this build. Configure with the AMD64 FFmpeg SDK (FFmpeg_ROOT).";
}

void BinkClose(BinkInfo*) {}
void BinkSetVolume(BinkInfo*, int) {}
void BinkPause(BinkInfo*, int) {}
void BinkGoto(BinkInfo*, unsigned int) {}
bool BinkAtEnd(BinkInfo*) { return true; }
int BinkWait(BinkInfo*) { return 1; }
bool BinkDoFrame(BinkInfo*) { return false; }
void BinkNextFrame(BinkInfo*) {}
const unsigned char* Frame_Pixels(BinkInfo*, std::uint32_t, int&) { return nullptr; }
bool Frame_Planes(BinkInfo*, VideoPlanes&) noexcept { return false; }

} // namespace LegacyBink
