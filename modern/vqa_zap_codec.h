// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>

struct _VQAHandleP;

namespace VqaAudio {

bool Decode_Zap(std::span<const unsigned char> compressed, std::span<unsigned char> pcm);
long Load_Zap(_VQAHandleP& vqa, unsigned long chunkSize);

} // namespace VqaAudio
