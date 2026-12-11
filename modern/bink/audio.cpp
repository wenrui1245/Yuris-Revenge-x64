// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio.h"

#include <algorithm>
#include <cstring>
#include <objbase.h>
#include <utility>

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/samplefmt.h>
}

namespace LegacyBink {

Audio::~Audio()
{
    Close();
}

bool Audio::Open(int sampleRate, int channels)
{
    Close();
    if (sampleRate < XAUDIO2_MIN_SAMPLE_RATE || sampleRate > XAUDIO2_MAX_SAMPLE_RATE
        || (channels != 1 && channels != 2)) {
        return false;
    }

    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = static_cast<WORD>(channels);
    format.nSamplesPerSec = static_cast<DWORD>(sampleRate);
    format.wBitsPerSample = sizeof(float) * 8;
    format.nBlockAlign = static_cast<WORD>(channels * sizeof(float));
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(com) && com != RPC_E_CHANGED_MODE) return false;
    uninitializeCom = SUCCEEDED(com);
    if (FAILED(XAudio2Create(&engine)) || FAILED(engine->CreateMasteringVoice(&master))
        || !CreateSource()) {
        Close();
        return false;
    }
    return true;
}

void Audio::Close()
{
    DestroySource();
    if (master) {
        master->DestroyVoice();
        master = nullptr;
    }
    if (engine) {
        engine->Release();
        engine = nullptr;
    }
    if (uninitializeCom) {
        CoUninitialize();
        uninitializeCom = false;
    }
}

bool Audio::CreateSource()
{
    if (FAILED(engine->CreateSourceVoice(&source, &format, XAUDIO2_VOICE_NOPITCH, 1.0f))) return false;
    if (FAILED(source->SetVolume(gain)) || (!paused && FAILED(source->Start()))) {
        DestroySource();
        return false;
    }
    return true;
}

void Audio::DestroySource()
{
    if (source) {
        source->DestroyVoice();
        source = nullptr;
    }
    submitted.clear();
    samples.clear();
}

bool Audio::Reset()
{
    DestroySource();
    return engine && CreateSource();
}

void Audio::Pause(bool pause)
{
    if (paused == pause) return;
    paused = pause;
    if (source && FAILED(pause ? source->Stop() : source->Start())) Close();
}

void Audio::SetVolume(int volume)
{
    gain = std::clamp(volume, 0, 32768) / 32768.0f;
    if (source && FAILED(source->SetVolume(gain))) Close();
}

unsigned Audio::QueuedBuffers() const
{
    XAUDIO2_VOICE_STATE state{};
    if (source) source->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    return state.BuffersQueued;
}

bool Audio::Pending() const
{
    return !samples.empty() || QueuedBuffers() != 0;
}

bool Audio::Submit(const AVFrame& frame, int skipSamples)
{
    const bool planar = frame.format == AV_SAMPLE_FMT_FLTP;
    const int channels = format.nChannels;
    if (!source || (!planar && frame.format != AV_SAMPLE_FMT_FLT)
        || frame.ch_layout.nb_channels != channels || frame.sample_rate != static_cast<int>(format.nSamplesPerSec)
        || frame.nb_samples <= 0 || skipSamples < 0 || skipSamples > frame.nb_samples || !frame.extended_data) {
        return false;
    }

    const int remaining = frame.nb_samples - skipSamples;
    if (!remaining) return true;
    const auto count = static_cast<std::size_t>(remaining) * channels;
    const auto planeBytes = static_cast<std::size_t>(frame.nb_samples) * (planar ? 1 : channels) * sizeof(float);
    const auto maxSamples = XAUDIO2_MAX_BUFFER_BYTES / sizeof(float);
    if (frame.linesize[0] <= 0 || planeBytes > static_cast<std::size_t>(frame.linesize[0])
        || count > maxSamples - samples.size()) {
        return false;
    }
    for (int plane = 0; plane < (planar ? channels : 1); ++plane) {
        if (!frame.extended_data[plane]) return false;
    }

    const auto first = samples.size();
    samples.resize(first + count);
    if (!planar || channels == 1) {
        const auto offset = static_cast<std::size_t>(skipSamples) * channels * sizeof(float);
        std::memcpy(samples.data() + first, frame.extended_data[0] + offset, count * sizeof(float));
    } else {
        const auto* left = reinterpret_cast<const float*>(frame.extended_data[0]) + skipSamples;
        const auto* right = reinterpret_cast<const float*>(frame.extended_data[1]) + skipSamples;
        auto* destination = samples.data() + first;
        for (int sample = 0; sample < remaining; ++sample) {
            *destination++ = left[sample];
            *destination++ = right[sample];
        }
    }
    return true;
}

bool Audio::Commit()
{
    if (!source) return false;
    if (samples.empty()) return true;
    const auto queued = QueuedBuffers();
    while (submitted.size() > queued) submitted.pop_front();
    // XAudio2 borrows the PCM until it finishes playing the queued buffer.
    auto& pcm = submitted.emplace_back(std::move(samples));
    samples.clear();
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = static_cast<UINT32>(pcm.size() * sizeof(float));
    buffer.pAudioData = reinterpret_cast<const BYTE*>(pcm.data());
    if (FAILED(source->SubmitSourceBuffer(&buffer))) {
        submitted.pop_back();
        return false;
    }
    return true;
}

} // namespace LegacyBink
