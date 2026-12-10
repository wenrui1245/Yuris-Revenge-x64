// SPDX-License-Identifier: GPL-3.0-or-later
#include "vqa_audio_timer.h"
#include "vqa_sos_codec.h"
#include "vqa_zap_codec.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <iostream>
#include <stdexcept>

#include "vqaplayp.h"
#include "ahandle.h"

namespace {

void Require(bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::atomic<DWORD_PTR> timerContext;
std::atomic<unsigned int> timerCalls;

void CALLBACK Record_Timer_Context(UINT, UINT, DWORD_PTR context, DWORD_PTR, DWORD_PTR)
{
    timerContext.store(context);
    ++timerCalls;
}

void CheckTimer()
{
    constexpr UINT period = 1000 / VQA_TIMETICKS;
    int context = 0;
    const UINT timer = Start_VQA_Audio_Timer(period, Record_Timer_Context, &context);
    Require(timer != 0, "start the periodic VQA audio timer");

    const auto start = GetTickCount64();
    while (timerCalls.load() < 2 && GetTickCount64() - start < 3000) {
        Sleep(1);
    }
    Stop_VQA_Audio_Timer(timer, period);
    const auto count = timerCalls.load();
    Require(count >= 2 && timerContext.load() == reinterpret_cast<DWORD_PTR>(&context),
        "periodic audio timer passes the full context address");
    Sleep(3 * period);
    Require(timerCalls.load() == count, "audio timer stops delivering callbacks");
    std::cout << "Timer context: 0x" << std::hex << reinterpret_cast<DWORD_PTR>(&context) << std::dec << '\n';
}

AHANDLE_CALLBACK_1 fillBlock;
AHANDLE_CALLBACK_2 completeBlock;
void* submittedBlock;
bool closed;

long __cdecl Record_Audio_Command(VQAHandle*, long action, void* buffer, long size)
{
    if (action == VQAAUDIO_OPEN) {
        if (size != sizeof(AhandleInitParams)) {
            return VQAERR_AUDIO;
        }
        const auto* params = static_cast<const AhandleInitParams*>(buffer);
        fillBlock = reinterpret_cast<AHANDLE_CALLBACK_1>(params->Callback1);
        completeBlock = reinterpret_cast<AHANDLE_CALLBACK_2>(params->Callback2);
    } else if (action == VQAAUDIO_LOAD) {
        submittedBlock = buffer;
    } else if (action == VQAAUDIO_CLOSE) {
        closed = true;
    }
    return VQAERR_NONE;
}

void CheckVqaCallbacks()
{
    std::array<unsigned char, 8> pcm{};
    std::array<bool, 2> loaded{true, true};
    std::array<short, 2> repeats{};
    VQAHandleP vqa{};
    auto* handle = reinterpret_cast<VQAHandle*>(&vqa);
    vqa.Config.AudioHandler = Record_Audio_Command;
    vqa.Config.AudioBufSize = pcm.size();
    vqa.Config.HMIBufSize = 4;
    vqa.Audio.Buffer = pcm.data();
    vqa.Audio.IsLoaded = loaded.data();
    vqa.Audio.BlockRepeats = repeats.data();
    vqa.Audio.NumAudBlocks = loaded.size();

    Require(VQA_OpenAudio(&vqa) == VQAERR_NONE && fillBlock && completeBlock,
        "VQA passes both callbacks in the native parameter block");
    Require(fillBlock(handle) == 4 && submittedBlock == pcm.data(), "VQA submits a PCM block");
    Require(completeBlock(handle, submittedBlock) == VQAERR_NONE && !loaded[0]
        && loaded[1] && vqa.Audio.Block2 == 1, "completion recognizes the full PCM pointer");
    Require(completeBlock(handle, pcm.data()) == VQAERR_AUDSYNC && loaded[1],
        "completion rejects an unexpected block without consuming audio");
    VQA_CloseAudio(&vqa);
    Require(closed, "VQA sends the close command");
    std::cout << "PCM buffer: " << static_cast<void*>(pcm.data()) << '\n';
}

void CheckSosDecoder()
{
    constexpr std::array<unsigned char, 4> stereo{0x71, 0x8f, 0x00, 0x7f};
    constexpr std::array<unsigned char, 8> monoPcm{1, 0, 12, 0, 0xee, 0xff, 0xea, 0xff};
    constexpr std::array<unsigned char, 16> stereoPcm{
        1, 0, 0, 0, 12, 0, 0, 0, 0xee, 0xff, 0xf5, 0xff, 0xea, 0xff, 19, 0
    };
    VQASOS state{1, 2, 3, 4};
    VQA_sosCODECInitStream(&state);
    Require(state.dwPredicted == 0 && state.wIndex == 0 && state.dwPredicted2 == 0 && state.wIndex2 == 0,
        "SOS predictor initialization");
    std::array<unsigned char, 8> mono{};
    Require(VqaAudio::Decode_SOS(std::span(stereo).first(1), std::span(mono).first(4), 1, state)
        && VqaAudio::Decode_SOS(std::span(stereo).subspan(1, 1), std::span(mono).last(4), 1, state)
        && mono == monoPcm && state.dwPredicted == -22 && state.wIndex == 480,
        "mono SOS PCM and state across packets");

    VQA_sosCODECInitStream(&state);
    std::array<unsigned char, 16> output{};
    std::copy(stereo.begin(), stereo.end(), output.end() - stereo.size());
    Require(VqaAudio::Decode_SOS(std::span(output).last(stereo.size()), output, 2, state)
        && output == stereoPcm && state.dwPredicted == -22 && state.wIndex == 480
        && state.dwPredicted2 == 19 && state.wIndex2 == 512,
        "SOS reads both stereo planes before overlapping PCM writes");

    Require(!VqaAudio::Decode_SOS(stereo, std::span(output).first(12), 2, state),
        "SOS rejects inconsistent compressed and PCM lengths");
    state.wIndex2 = 1;
    Require(!VqaAudio::Decode_SOS(stereo, output, 2, state) && output == stereoPcm
        && state.dwPredicted == -22 && state.dwPredicted2 == 19,
        "SOS rejects an invalid right channel index before writing PCM");
}

void CheckZapDecoder()
{
    constexpr std::array<unsigned char, 10> encoded{0x81, 0, 254, 0x40, 0xf0, 0, 0x87, 0xaf, 0xb0, 0xc2};
    constexpr std::array<unsigned char, 13> expected{0, 254, 245, 253, 254, 253, 251, 251, 10, 250, 250, 250, 250};
    std::array<unsigned char, expected.size()> pcm{};
    std::ranges::copy(encoded, pcm.begin() + 3);
    Require(VqaAudio::Decode_Zap(std::span(pcm).last(encoded.size()), pcm) && pcm == expected,
        "SND1 handles packed deltas, wrapping immediate deltas and repeats with overlapping buffers");
    Require(!VqaAudio::Decode_Zap(std::span(encoded).first(7), pcm)
        && !VqaAudio::Decode_Zap(encoded, std::span(pcm).first(12)),
        "SND1 rejects incomplete data and commands that exceed the PCM length");
}

std::span<const unsigned char> zapInput;

long __cdecl Read_Zap_Chunk(VQAHandle*, long command, void* buffer, long length)
{
    if (length < 0 || static_cast<std::size_t>(length) > zapInput.size()) return 1;
    if (command == VQACMD_READ) {
        std::ranges::copy(zapInput.first(length), static_cast<unsigned char*>(buffer));
    } else if (command != VQACMD_SEEK) {
        return 1;
    }
    zapInput = zapInput.subspan(length);
    return 0;
}

void CheckZapLoader()
{
    constexpr std::array<unsigned char, 8> raw{3, 0, 3, 0, 17, 128, 255, 0xcc};
    constexpr std::array<unsigned char, 8> compressed{5, 0, 3, 0, 0x80, 254, 0xc3, 0xcc};
    std::array<unsigned char, 6> ring{0, 0, 0, 0, 0, 0xcc};
    std::array<unsigned char, 4> temporary{0, 0, 0, 0xcc};
    std::array<bool, 5> ready{};
    VQAHandleP vqa{};
    vqa.Config.OptionFlags = VQAOPTF_AUDIO;
    vqa.Config.StreamHandler = Read_Zap_Chunk;
    vqa.Config.AudioBufSize = 5;
    vqa.Config.HMIBufSize = 1;
    vqa.Audio.Buffer = ring.data();
    vqa.Audio.TempBuf = temporary.data();
    vqa.Audio.TempBufSize = 3;
    vqa.Audio.IsLoaded = ready.data();
    vqa.Audio.NumAudBlocks = ready.size();
#if VQAVOC_ON && VQAAUDIO_ON
    vqa.vocfh = -1;
#endif

    zapInput = raw;
    Require(VqaAudio::Load_Zap(vqa, 7) == VQAERR_NONE && zapInput.empty()
        && vqa.Audio.TempBufLen == 3 && temporary == std::array<unsigned char, 4>{17, 128, 255, 0xcc},
        "SND1 consumes odd chunk padding without copying it into a full temporary buffer");
    zapInput = raw;
    Require(VqaAudio::Load_Zap(vqa, 8) == VQAERR_NONE && zapInput.empty() && temporary.back() == 0xcc,
        "SND1 also recognizes alignment accounted for in the outer chunk size");
    vqa.Audio.TempBufLen = 0;

    zapInput = std::span(compressed).first(7);
    Require(VqaAudio::Load_Zap(vqa, 7) == VQAERR_READ && vqa.Audio.AudBufPos == 0
        && std::ranges::none_of(ready, [](bool loaded) { return loaded; }),
        "SND1 does not publish audio blocks when the stream is missing the pad byte");

    zapInput = compressed;
    Require(VqaAudio::Load_Zap(vqa, 7) == VQAERR_NONE && zapInput.empty()
        && ring == std::array<unsigned char, 6>{254, 254, 254, 254, 254, 0xcc}
        && vqa.Audio.AudBufPos == 5 && std::ranges::all_of(ready, [](bool loaded) { return loaded; }),
        "SND1 decodes a large packet directly into the ring buffer and marks its blocks");

    zapInput = compressed;
    Require(VqaAudio::Load_Zap(vqa, 7) == VQAERR_AUDIO && vqa.Audio.TempBufLen == 0,
        "SND1 rejects a packet that cannot fit while the ring buffer is busy");

    zapInput = raw;
    Require(VqaAudio::Load_Zap(vqa, 6) == VQAERR_READ && zapInput.size() == 4,
        "SND1 checks the encoded length against the IFF chunk before reading payload");
    vqa.Config.OptionFlags = 0;
    zapInput = raw;
    Require(VqaAudio::Load_Zap(vqa, 7) == VQAERR_NONE && zapInput.empty(),
        "SND1 skips the entire padded chunk when audio is disabled");
}

} // namespace

int main()
{
    try {
        CheckTimer();
        CheckVqaCallbacks();
        CheckSosDecoder();
        CheckZapDecoder();
        CheckZapLoader();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
