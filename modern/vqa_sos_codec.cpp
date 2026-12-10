// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "vqa_sos_codec.h"

#include <algorithm>
#include <array>
#include <functional>
#include <vector>

#include "vqalib/cmp.h"

namespace {

constexpr std::array<int, 89> stepSizes{
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41,
    45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209,
    230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
    11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086,
    29794, 32767
};
constexpr std::array<int, 8> indexDelta{-1, -1, -1, -1, 2, 4, 6, 8};
constexpr int maxIndex = static_cast<int>(stepSizes.size()) - 1;
// SN2J and the original decoder store a byte offset into a 16-word table row.
constexpr int indexStride = 32;
constexpr int minSample = -32768;
constexpr int maxSample = 32767;

struct ChannelState {
    long predictor;
    short packedIndex;
};

bool Valid_Channel(long predictor, short index)
{
    return predictor >= minSample && predictor <= maxSample
        && index >= 0 && index <= maxIndex * indexStride && index % indexStride == 0;
}

ChannelState Decode_Channel(std::span<const unsigned char> compressed, unsigned char* pcm,
    unsigned int stride, long predictor, short packedIndex)
{
    int sample = static_cast<int>(predictor);
    int index = packedIndex / indexStride;
    std::size_t offset = 0;
    for (const unsigned char byte : compressed) {
        for (const int code : {byte & 15, byte >> 4}) {
            const int step = stepSizes[index];
            const int difference = (step >> 3) + ((code & 1) ? (step >> 2) : 0)
                + ((code & 2) ? (step >> 1) : 0) + ((code & 4) ? step : 0);
            sample = std::clamp(sample + ((code & 8) ? -difference : difference), minSample, maxSample);
            index = std::clamp(index + indexDelta[code & 7], 0, maxIndex);
            const auto word = static_cast<unsigned short>(sample);
            pcm[offset] = static_cast<unsigned char>(word);
            pcm[offset + 1] = static_cast<unsigned char>(word >> 8);
            offset += stride;
        }
    }
    return {sample, static_cast<short>(index * indexStride)};
}

} // namespace

extern "C" void __cdecl VQA_sosCODECInitStream(VQASOS* state)
{
    *state = {};
}

bool VqaAudio::Decode_SOS(std::span<const unsigned char> compressed, std::span<unsigned char> pcm,
    unsigned short channels, VQASOS& state)
{
    const bool stereo = channels == 2;
    if ((!stereo && channels != 1) || pcm.size() % 4 != 0 || pcm.size() / 4 != compressed.size()
        || (stereo && compressed.size() % 2 != 0) || !Valid_Channel(state.dwPredicted, state.wIndex)
        || (stereo && !Valid_Channel(state.dwPredicted2, state.wIndex2))) {
        return false;
    }
    if (compressed.empty()) {
        return true;
    }

    // The loader often places compressed data at the end of the output allocation.
    // Preserve both channel planes if writing PCM would reach them before decoding finishes.
    std::vector<unsigned char> saved;
    const std::less<const unsigned char*> before;
    if (before(compressed.data(), pcm.data() + pcm.size())
        && before(pcm.data(), compressed.data() + compressed.size())) {
        saved.assign(compressed.begin(), compressed.end());
        compressed = saved;
    }

    const auto channelBytes = compressed.size() / channels;
    const auto stride = channels * 2;
    const auto left = Decode_Channel(compressed.first(channelBytes), pcm.data(), stride, state.dwPredicted, state.wIndex);
    state.dwPredicted = left.predictor;
    state.wIndex = left.packedIndex;
    if (stereo) {
        const auto right = Decode_Channel(compressed.last(channelBytes), pcm.data() + 2, stride, state.dwPredicted2, state.wIndex2);
        state.dwPredicted2 = right.predictor;
        state.wIndex2 = right.packedIndex;
    }
    return true;
}
