// SPDX-License-Identifier: GPL-3.0-or-later
#include "vqa_audio_timer.h"
#include "vqa_sos_codec.h"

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

} // namespace

int main()
{
    try {
        CheckTimer();
        CheckVqaCallbacks();
        CheckSosDecoder();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
