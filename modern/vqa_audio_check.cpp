// SPDX-License-Identifier: GPL-3.0-or-later
#include "vqa_audio_timer.h"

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

} // namespace

int main()
{
    try {
        CheckTimer();
        CheckVqaCallbacks();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
