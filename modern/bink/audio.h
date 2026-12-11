// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <deque>
#include <vector>
#include <xaudio2.h>

struct AVFrame;

namespace LegacyBink {

class Audio {
public:
    Audio() = default;
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    bool Open(int sampleRate, int channels);
    void Close();
    bool Submit(const AVFrame& frame, int skipSamples = 0);
    bool Commit();
    bool Reset();
    void Pause(bool pause);
    void SetVolume(int volume);
    bool Pending() const;

private:
    bool CreateSource();
    void DestroySource();
    unsigned QueuedBuffers() const;

    IXAudio2* engine{};
    IXAudio2MasteringVoice* master{};
    IXAudio2SourceVoice* source{};
    WAVEFORMATEX format{};
    std::vector<float> samples;
    std::deque<std::vector<float>> submitted;
    float gain = 1.0f;
    bool paused{};
    bool uninitializeCom{};
};

} // namespace LegacyBink
