// SPDX-License-Identifier: GPL-3.0-or-later
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>

#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "always.h"
#include "ahandle.h"
#include "goptions.h"
#include "vqa_buffer_callbacks.h"
#include "vqaplayp.h"

static_assert(sizeof(void*) == 8 && sizeof(VQAHeader) == 42);

GameOptionsClass Options;
OptionsClass::OptionsClass() : VoiceVolume(1.0f) {}
int AudioGetLogVolume(int) { return 0; }
int FUN_00407000() { return 1; }

namespace {
constexpr unsigned frameCount = 5;
constexpr unsigned audioBlockSize = 64;
constexpr unsigned char firstPixel = 0x2a;
constexpr unsigned char firstSample = 0x40;

void Require(bool condition, const char* error)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", error);
        std::exit(1);
    }
}

using Bytes = std::vector<unsigned char>;

void AppendChunk(Bytes& destination, const char (&id)[5], const Bytes& payload)
{
    destination.insert(destination.end(), id, id + 4);
    const auto size = payload.size();
    for (int shift = 24; shift >= 0; shift -= 8) {
        destination.push_back(static_cast<unsigned char>(size >> shift));
    }
    destination.insert(destination.end(), payload.begin(), payload.end());
    if (size % 2) destination.push_back(0);
}

template<class T>
Bytes ObjectBytes(const T& object)
{
    const auto* begin = reinterpret_cast<const unsigned char*>(&object);
    return Bytes(begin, begin + sizeof(T));
}

Bytes MakeMovie()
{
    VQAHeader header{};
    header.Version = VQAHD_VER2;
    header.Flags = VQAHDF_AUDIO | VQAHDF_SNDJUMP;
    header.Frames = frameCount;
    header.ImageWidth = header.ImageHeight = header.BlockWidth = header.BlockHeight = 4;
    header.FPS = 15;
    header.Groupsize = frameCount;
    header.CBentries = 1;
    header.SampleRate = 22050;
    header.Channels = 1;
    header.BitsPerSample = 8;

    Bytes body{'W', 'V', 'Q', 'A'};
    AppendChunk(body, "VQHD", ObjectBytes(header));
    VQALoopInfo::HEADER loopHeader{};
    loopHeader.Count = 1;
    loopHeader.Flags = VQALOOPF_DATAVALID;
    Bytes loop;
    AppendChunk(loop, "LINH", ObjectBytes(loopHeader));
    AppendChunk(loop, "LIND", ObjectBytes(VQALoopInfo::DATA{0, frameCount - 1}));
    AppendChunk(body, "LINF", loop);
    const auto offsets = body.size() + 8;
    AppendChunk(body, "FINF", Bytes(4 * frameCount));
    for (unsigned frame = 0; frame < frameCount; ++frame) {
        const auto offset = (8 + body.size()) / 2;
        for (unsigned byte = 0; byte < 4; ++byte) {
            body[offsets + frame * 4 + byte] = static_cast<unsigned char>(offset >> (byte * 8));
        }
        AppendChunk(body, "SND0", Bytes(audioBlockSize, firstSample + frame));
        Bytes video;
        if (frame == 0) AppendChunk(video, "CBF0", Bytes(16, firstPixel));
        AppendChunk(video, "VPT0", frame == 0 ? Bytes{0, 0} : Bytes{static_cast<unsigned char>(firstPixel + frame), 0xff});
        AppendChunk(body, "VQFR", video);
    }
    Bytes file;
    AppendChunk(file, "FORM", body);
    return file;
}

struct FakeBuffer final : IDirectSoundBuffer {
    std::array<unsigned char, audioBlockSize * 2> data{};
    unsigned char first{};
    bool active{};
    bool playing{};
    DWORD cursor{};
    std::atomic<unsigned> ticks{};
    unsigned releases{};
    unsigned starts{};
    unsigned creates{};

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        Require(active && !playing, "stop before releasing the DirectSound buffer");
        active = false;
        ++releases;
        return 0;
    }
    HRESULT STDMETHODCALLTYPE GetCaps(LPDSBCAPS) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetCurrentPosition(LPDWORD play, LPDWORD write) override
    {
        Require(active, "get position only while buffer is owned");
        if (playing) {
            cursor ^= audioBlockSize;
            ++ticks;
        }
        if (play) *play = cursor;
        if (write) *write = cursor;
        return DS_OK;
    }
    HRESULT STDMETHODCALLTYPE GetFormat(LPWAVEFORMATEX, DWORD, LPDWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetVolume(LPLONG) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetPan(LPLONG) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetFrequency(LPDWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetStatus(LPDWORD status) override
    {
        Require(active, "get status only while buffer is owned");
        *status = playing ? (DSBSTATUS_PLAYING | DSBSTATUS_LOOPING) : 0;
        return DS_OK;
    }
    HRESULT STDMETHODCALLTYPE Initialize(LPDIRECTSOUND, LPCDSBUFFERDESC) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Lock(DWORD offset, DWORD size, LPVOID* firstPtr, LPDWORD firstSize,
        LPVOID* secondPtr, LPDWORD secondSize, DWORD) override
    {
        Require(active && offset + size <= data.size(), "PCM write fits the synthetic ring");
        *firstPtr = data.data() + offset;
        *firstSize = size;
        *secondPtr = nullptr;
        *secondSize = 0;
        return DS_OK;
    }
    HRESULT STDMETHODCALLTYPE Play(DWORD, DWORD, DWORD) override
    {
        Require(active, "play only while buffer is owned");
        if (!playing) first = data[0];
        playing = true;
        ++starts;
        return DS_OK;
    }
    HRESULT STDMETHODCALLTYPE SetCurrentPosition(DWORD position) override { cursor = position; return DS_OK; }
    HRESULT STDMETHODCALLTYPE SetFormat(LPCWAVEFORMATEX) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetVolume(LONG) override { return DS_OK; }
    HRESULT STDMETHODCALLTYPE SetPan(LONG) override { return DS_OK; }
    HRESULT STDMETHODCALLTYPE SetFrequency(DWORD) override { return DS_OK; }
    HRESULT STDMETHODCALLTYPE Stop() override
    {
        Require(active, "stop only while buffer is owned");
        playing = false;
        return DS_OK;
    }
    HRESULT STDMETHODCALLTYPE Unlock(LPVOID, DWORD, LPVOID, DWORD) override { return DS_OK; }
    HRESULT STDMETHODCALLTYPE Restore() override { return DS_OK; }
} audioBuffer;

struct FakeSound final : IDirectSound {
    bool failNextCreate{};

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE CreateSoundBuffer(LPCDSBUFFERDESC desc, LPDIRECTSOUNDBUFFER* buffer, LPUNKNOWN) override
    {
        Require(!audioBuffer.active && desc->dwBufferBytes == audioBuffer.data.size()
            && desc->lpwfxFormat->nSamplesPerSec == 22050 && desc->lpwfxFormat->nChannels == 1
            && desc->lpwfxFormat->wBitsPerSample == 8, "open the expected PCM buffer");
        if (failNextCreate) {
            failNextCreate = false;
            *buffer = nullptr;
            return DSERR_GENERIC;
        }
        audioBuffer.data.fill(0);
        audioBuffer.active = true;
        ++audioBuffer.creates;
        *buffer = &audioBuffer;
        return DS_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCaps(LPDSCAPS) override { return DS_OK; }
    HRESULT STDMETHODCALLTYPE DuplicateSoundBuffer(LPDIRECTSOUNDBUFFER, LPDIRECTSOUNDBUFFER*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetCooperativeLevel(HWND, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Compact() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetSpeakerConfig(LPDWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetSpeakerConfig(DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Initialize(LPCGUID) override { return E_NOTIMPL; }
} sound;

std::atomic<VQAHandle*> owner;
std::atomic<unsigned> fills, completions;
AHANDLE_CALLBACK_1 originalFill;
AHANDLE_CALLBACK_2 originalComplete;
std::array<unsigned char, 16> image;
std::vector<long> frames;
unsigned loopEvents;
long breakFrame = -1;
unsigned long clockTick;
int allocations;

long __cdecl Fill(VQAHandle* handle)
{
    Require(handle == owner && reinterpret_cast<std::uintptr_t>(handle) > 0xffffffffULL,
        "audio fill receives the full live handle");
    ++fills;
    return originalFill(handle);
}

long __cdecl Complete(VQAHandle* handle, void* bytes)
{
    Require(handle == owner && reinterpret_cast<std::uintptr_t>(handle) > 0xffffffffULL,
        "audio completion receives the full live handle");
    ++completions;
    return originalComplete(handle, bytes);
}

long __cdecl Audio(VQAHandle* handle, long action, void* buffer, long bytes)
{
    if (action == VQAAUDIO_OPEN) {
        Require(!owner, "previous movie released its audio handler");
        auto params = *static_cast<AhandleInitParams*>(buffer);
        originalFill = reinterpret_cast<AHANDLE_CALLBACK_1>(params.Callback1);
        originalComplete = reinterpret_cast<AHANDLE_CALLBACK_2>(params.Callback2);
        params.Callback1 = reinterpret_cast<void*>(Fill);
        params.Callback2 = reinterpret_cast<void*>(Complete);
        owner = handle;
        return Stream_Audio_Handler(handle, action, &params, bytes);
    }
    const auto rc = Stream_Audio_Handler(handle, action, buffer, bytes);
    if (action == VQAAUDIO_CLOSE) {
        Require(owner == handle, "close the open audio owner");
        owner = nullptr;
    }
    return rc;
}

std::intptr_t __cdecl Memory(VQAHandle* handle, long action, void* buffer, long bytes)
{
    if (action == VQAMEM_FREE) {
        Require(!owner, "close audio before freeing movie buffers");
        if (buffer) --allocations;
    }
    const auto result = VQA_Memory_Handler(handle, action, buffer, bytes);
    if (action == VQAMEM_ALLOC && result) ++allocations;
    return result;
}

unsigned long __cdecl Clock(VQAHandle*) { return clockTick; }

std::intptr_t __cdecl Event(VQAHandle* handle, long action, void* value, long loopId)
{
    if (action == VQAEVENT_LOOPED) {
        Require(handle == owner && reinterpret_cast<std::intptr_t>(value) == 0 && loopId == 0,
            "loop event carries its live handle, restart frame number and loop ID");
        ++loopEvents;
    }
    return 0;
}

long __cdecl Draw(VQAHandle* movie, long frame)
{
    Require(frame >= 0 && frame < frameCount, "draw callback receives a frame number");
    const auto* pixels = reinterpret_cast<VQAHandleP*>(movie)->Drawer.ImageBuf;
    for (unsigned index = 0; index < image.size(); ++index) {
        Require(pixels[index] == firstPixel + frame, "decode every pixel in the synthetic frame");
    }
    frames.push_back(frame);
    return frame == breakFrame;
}

VQAConfig Config()
{
    VQAConfig config;
    VQA_DefaultConfig(&config);
    config.RefreshRate = VQA_TIMETICKS;
    config.TimerCallback = Clock;
    config.AudioHandler = Audio;
    config.MemoryHandler = Memory;
    config.DrawerCallback = Draw;
    config.NumFrameBufs = 3;
    config.NumCBBufs = 1;
    config.HMIBufSize = audioBlockSize;
    config.AudioBufSize = audioBlockSize * 16;
    config.DrawFlags = VQACFGF_BUFFER | VQACFGF_NOSKIP;
    config.ImageBuf = image.data();
    config.ImageWidth = config.ImageHeight = 4;
    config.X1 = config.Y1 = 0;
    return config;
}

void WriteMovie(const char* path)
{
    const auto data = MakeMovie();
    auto* file = std::fopen(path, "wb");
    Require(file && std::fwrite(data.data(), 1, data.size(), file) == data.size()
        && std::fclose(file) == 0, "write the synthetic VQA");
}

VQAHandle* Open(const char* path, bool ownedImage = false, bool loops = false)
{
    frames.clear();
    clockTick = 0;
    auto config = Config();
    if (ownedImage) config.ImageBuf = nullptr;
    if (loops) {
        config.OptionFlags |= VQAOPTF_LOOPS;
        config.EventHandler = Event;
    }
    VQAHandle* movie = nullptr;
    Require(VQA_Open(path, &config, &movie) == VQAERR_NONE && movie, "open the synthetic audio/video VQA");
    return movie;
}

void WaitForCompletion(unsigned previous)
{
    const auto deadline = GetTickCount64() + 2000;
    while (completions == previous && GetTickCount64() < deadline) Sleep(1);
    Require(completions > previous, "the WinMM timer completes a PCM block");
}

void Close(VQAHandle* movie)
{
    VQA_Close(movie);
    const unsigned callbacks = fills + completions;
    Sleep(3 * (1000 / VQA_TIMETICKS));
    Require(fills + completions == callbacks && !owner && !audioBuffer.active && allocations == 0,
        "close joins callbacks, releases DirectSound and frees all VQA allocations");
}

long Walk(VQAHandle* movie)
{
    const long result = VQA_Play(movie, VQAMODE_WALK, 0);
    clockTick += VQA_TIMETICKS / 15;
    return result;
}

void Play(const char* path)
{
    for (int iteration = 0; iteration < 2; ++iteration) {
        auto* movie = Open(path);
        const unsigned before = completions;
        Require(Walk(movie) == 0 && audioBuffer.first == firstSample, "draw frame zero and submit its PCM");
        WaitForCompletion(before);
        Require(VQA_Play(movie, VQAMODE_PAUSE, 0) == VQAERR_PAUSED, "pause active playback");
        const unsigned paused = completions;
        Sleep(3 * (1000 / VQA_TIMETICKS));
        Require(completions == paused && frames == std::vector<long>{0}, "do not draw or submit callbacks while paused");
        Walk(movie);
        WaitForCompletion(paused);
        long result = VQAERR_NONE;
        for (unsigned step = 0; step < 2 * frameCount && result != VQAERR_EOF; ++step) result = Walk(movie);
        Require(result == VQAERR_EOF && frames == std::vector<long>{0, 1, 2, 3, 4}, "walk all frames and stop naturally");
        Require(!audioBuffer.active, "EOF releases the playback buffer");
        Close(movie);
    }
}

void Stop(const char* path)
{
    auto* movie = Open(path);
    reinterpret_cast<VQAHandleP*>(movie)->Config.OptionFlags |= VQAOPTF_STEP;
    Require(VQA_Play(movie, VQAMODE_STOP, 0) == VQAERR_EOF
        && frames.empty() && !audioBuffer.active && audioBuffer.starts == 0,
        "stop before playback does not draw or start audio");
    Close(movie);

    movie = Open(path);
    reinterpret_cast<VQAHandleP*>(movie)->Config.OptionFlags |= VQAOPTF_STEP;
    Require(Walk(movie) == 0, "draw before testing explicit stop");
    Require(VQA_Play(movie, VQAMODE_PAUSE, 0) == VQAERR_PAUSED, "pause before testing explicit stop");
    const auto starts = audioBuffer.starts;
    Require(VQA_Play(movie, VQAMODE_STOP, 0) == VQAERR_EOF && !audioBuffer.active
        && audioBuffer.starts == starts && frames == std::vector<long>{0},
        "stop from pause neither restarts audio nor draws additional frames");
    Close(movie);

    movie = Open(path);
    Require(Walk(movie) == 0 && VQA_Play(movie, VQAMODE_PAUSE, 0) == VQAERR_PAUSED,
        "start and pause before closing directly");
    Close(movie);
}

void Loop(const char* path)
{
    auto* movie = Open(path, false, true);
    Require(VQA_SetLoop(movie, 0, 1, VQALOOP_NORMAL) == VQAERR_NONE, "select the synthetic repeat");
    const unsigned before = completions;
    Require(Walk(movie) == 0, "draw the first frame of the repeat");
    WaitForCompletion(before);
    long result = VQAERR_NONE;
    for (unsigned step = 0; step < 4 * frameCount && result != VQAERR_EOF; ++step) result = Walk(movie);
    Require(result == VQAERR_EOF && frames == std::vector<long>{0, 1, 2, 3, 4, 0, 1, 2, 3, 4}
        && loopEvents == 1, "draw one complete repeat and report it once");
    Close(movie);
}

void Skip(const char* path)
{
    auto* movie = Open(path, true);
    const unsigned before = completions;
    Require(Walk(movie) == 0, "draw before testing the game Escape sequence");
    WaitForCompletion(before);
    VQA_Reset(movie);
    Require(!audioBuffer.active, "reset after early user exit synchronously stops audio");
    const unsigned stopped = completions;
    Sleep(3 * (1000 / VQA_TIMETICKS));
    Require(stopped == completions, "no PCM callback after early reset");
    Close(movie);

    movie = Open(path);
    Require(Walk(movie) == 0 && audioBuffer.first == firstSample, "play frame and sample zero after reopening");
    WaitForCompletion(stopped);
    breakFrame = 1;
    Require(Walk(movie) == VQAERR_EOF && !audioBuffer.active
        && frames == std::vector<long>{0, 1}, "draw callback can terminate playback");
    Close(movie);
}

void Replay(const char* path, bool pauseBeforeReset)
{
    auto* movie = Open(path, true);
    const unsigned before = completions;
    Require(Walk(movie) == 0, "draw before testing same-handle replay");
    WaitForCompletion(before);
    if (pauseBeforeReset) {
        Require(VQA_Play(movie, VQAMODE_PAUSE, 0) == VQAERR_PAUSED, "pause before rewinding");
    }
    VQA_Reset(movie);
    const unsigned stopped = completions;
    Require(VQA_SeekFrame(movie, 0, 0) == 0, "rewind a skipped movie for another play");
    frames.clear();
    const auto result = Walk(movie);
    if (result != 0 || audioBuffer.first != firstSample) {
        std::fprintf(stderr, "Replay frame=%ld, PCM=%u\n", result, audioBuffer.first);
    }
    Require(result == 0 && audioBuffer.first == firstSample, "reuse the same handle from frame and sample zero");
    WaitForCompletion(stopped);
    Close(movie);
}

void OpenFailure(const char* path)
{
    auto config = Config();
    config.AudioHandler = nullptr;
    VQAHandle* movie = nullptr;
    Require(VQA_Open(path, &config, &movie) == VQAERR_NOAHANDL && !movie && !allocations,
        "missing audio handler returns its error and cleans up the partial open");
    Close(Open(path));
}

void Retry(const char* path)
{
    auto* movie = Open(path);
    sound.failNextCreate = true;
    Require(Walk(movie) == 0 && !sound.failNextCreate && !audioBuffer.active && owner == movie && fills == 0,
        "failed DirectSound allocation leaves an open owner with no live PCM buffer");
    VQA_Reset(movie);
    Require(VQA_SeekFrame(movie, 0, 0) == 0 && Walk(movie) == 0 && audioBuffer.first == firstSample,
        "restart PCM from zero after DirectSound creation fails");
    WaitForCompletion(0);
    Close(movie);
}
}

LPDIRECTSOUND GetDirectSoundObject() { return &sound; }
unsigned int Get_Game_Time_50() { return clockTick; }

int main(int argc, char** argv)
{
    Require(argc == 2, "select play, loop, stop, skip, replay, paused-replay, open-failure or retry");
    const char* path = "vqa_lifecycle_synthetic.vqa";
    WriteMovie(path);
    if (std::strcmp(argv[1], "play") == 0) Play(path);
    else if (std::strcmp(argv[1], "loop") == 0) Loop(path);
    else if (std::strcmp(argv[1], "stop") == 0) Stop(path);
    else if (std::strcmp(argv[1], "skip") == 0) Skip(path);
    else if (std::strcmp(argv[1], "replay") == 0) Replay(path, false);
    else if (std::strcmp(argv[1], "paused-replay") == 0) Replay(path, true);
    else if (std::strcmp(argv[1], "open-failure") == 0) OpenFailure(path);
    else if (std::strcmp(argv[1], "retry") == 0) Retry(path);
    else Require(false, "unknown VQA fixture scenario");
    Require(std::remove(path) == 0 && audioBuffer.creates == audioBuffer.releases, "release the file and every created DirectSound buffer");
    std::printf("PASS: VQA %s\n", argv[1]);
}
