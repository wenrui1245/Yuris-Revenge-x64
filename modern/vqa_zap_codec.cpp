// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "vqa_zap_codec.h"
#include <algorithm>
#include <climits>
#include <cstdio>
#include <functional>
#include <vector>

#include "vqalib/vqaplayp.h"

namespace {

constexpr int delta2[]{-2, -1, 0, 1};
constexpr int delta4[]{-9, -8, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 8};

} // namespace

bool VqaAudio::Decode_Zap(std::span<const unsigned char> compressed, std::span<unsigned char> pcm)
{
    if (compressed.empty() || pcm.empty()) return compressed.empty() && pcm.empty();

    // The loader places compressed bytes at the end of the PCM allocation.
    std::vector<unsigned char> saved;
    const std::less<const unsigned char*> before;
    if (before(compressed.data(), pcm.data() + pcm.size())
        && before(pcm.data(), compressed.data() + compressed.size())) {
        saved.assign(compressed.begin(), compressed.end());
        compressed = saved;
    }

    unsigned char previous = 0x80;
    while (!compressed.empty() && !pcm.empty()) {
        const unsigned int code = compressed.front();
        compressed = compressed.subspan(1);
        const unsigned int mode = code >> 6;
        const auto count = (code & 0x3f) + 1;

        if (mode < 2) {
            const unsigned int bits = mode == 0 ? 2 : 4;
            const auto mask = (1u << bits) - 1;
            const auto* deltas = mode == 0 ? delta2 : delta4;
            if (count > compressed.size() || count * (8 / bits) > pcm.size()) return false;
            for (unsigned int packed : compressed.first(count)) {
                for (unsigned int shift = 0; shift < 8; shift += bits) {
                    previous = static_cast<unsigned char>(std::clamp(previous + deltas[(packed >> shift) & mask], 0, 255));
                    pcm.front() = previous;
                    pcm = pcm.subspan(1);
                }
            }
            compressed = compressed.subspan(count);
        } else if (mode == 2 && (code & 0x20)) {
            // The immediate delta wraps at 8 bits. Only packed deltas saturate.
            const auto delta = static_cast<int>(code & 0x1f) - ((code & 0x10) ? 32 : 0);
            previous = static_cast<unsigned char>(previous + delta);
            pcm.front() = previous;
            pcm = pcm.subspan(1);
        } else {
            if (count > pcm.size()) return false;
            if (mode == 2) {
                if (count > compressed.size()) return false;
                std::copy_n(compressed.begin(), count, pcm.begin());
                previous = compressed[count - 1];
                compressed = compressed.subspan(count);
            } else {
                std::fill_n(pcm.begin(), count, previous);
            }
            pcm = pcm.subspan(count);
        }
    }
    return compressed.empty() && pcm.empty();
}

long VqaAudio::Load_Zap(VQAHandleP& vqa, unsigned long chunkSize)
{
    auto& audio = vqa.Audio;
    const auto& config = vqa.Config;
    auto* handle = reinterpret_cast<VQAHandle*>(&vqa);
    const auto paddedSize = PADSIZE(chunkSize);
    if (paddedSize < chunkSize || paddedSize > LONG_MAX) return VQAERR_READ;

    if (!(config.OptionFlags & VQAOPTF_AUDIO) || !audio.Buffer
#if VQAVOC_ON && VQAAUDIO_ON
        || vqa.vocfh != -1
#endif
        ) {
        return config.StreamHandler(handle, VQACMD_SEEK, reinterpret_cast<void*>(SEEK_CUR), paddedSize)
            ? VQAERR_SEEK : VQAERR_NONE;
    }

    ZAPHeader header{};
    if (chunkSize < sizeof(header) || config.StreamHandler(handle, VQACMD_READ, &header, sizeof(header))) {
        return VQAERR_READ;
    }
    const auto payloadSize = chunkSize - sizeof(header);
    if (payloadSize != header.CompSize && payloadSize != PADSIZE(header.CompSize)) return VQAERR_READ;

    const bool raw = header.CompSize == header.UnCompSize;
    const bool direct = header.UnCompSize > audio.TempBufSize && audio.AudBufPos == 0;
    const auto capacity = direct ? std::max(0L, config.AudioBufSize) : audio.TempBufSize;
    auto* destination = direct ? audio.Buffer : audio.TempBuf;
    if (!destination || header.UnCompSize > capacity || audio.BufferOffset > header.UnCompSize) {
        return VQAERR_AUDIO;
    }
    if (direct && (config.HMIBufSize <= 0 || !audio.IsLoaded
        || header.UnCompSize / config.HMIBufSize > audio.NumAudBlocks)) {
        return VQAERR_AUDIO;
    }

    auto* encoded = destination;
    std::vector<unsigned char> scratch;
    if (!raw) {
        if (header.CompSize <= capacity) {
            encoded = destination + capacity - header.CompSize;
        } else {
            scratch.resize(header.CompSize);
            encoded = scratch.data();
        }
    }
    if (header.CompSize && config.StreamHandler(handle, VQACMD_READ, encoded, header.CompSize)) {
        return VQAERR_READ;
    }
    unsigned char padding;
    if (paddedSize - sizeof(header) != header.CompSize && config.StreamHandler(handle, VQACMD_READ, &padding, 1)) {
        return VQAERR_READ;
    }
    if (!raw && !Decode_Zap({encoded, header.CompSize}, {destination, header.UnCompSize})) {
        return VQAERR_AUDIO;
    }

    if (direct) {
        audio.AudBufPos += header.UnCompSize;
        std::fill_n(audio.IsLoaded, header.UnCompSize / config.HMIBufSize, true);
    } else {
        audio.TempBufLen = header.UnCompSize;
    }
    return VQAERR_NONE;
}
