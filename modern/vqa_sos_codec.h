// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>

struct _VQA_SOS_COMPRESS_INFO;

namespace VqaAudio {

bool Decode_SOS(std::span<const unsigned char> compressed, std::span<unsigned char> pcm,
    unsigned short channels, _VQA_SOS_COMPRESS_INFO& state);

} // namespace VqaAudio
