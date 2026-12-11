// SPDX-License-Identifier: GPL-3.0-or-later
// No audio hardware or game data. Run with audio_streamer_lifecycle_check.ps1.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include "auddev.h"
#include "audstrm.h"

#if !defined(YR_MODERN_BUILD) || !defined(_WIN64)
#error This fixture exercises the modern x64 audio path.
#endif

namespace {
long liveAllocations;
int failAfter = -1;
unsigned allocationAttempts;
bool tracing;
char events[16];
unsigned eventCount;
void* watchedStream;
void* watchedStreamer;
AudioChannel* watchedChannel;

void Require(bool condition, const char* message)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

void Record(char event)
{
    if (tracing) {
        Require(eventCount + 1 < sizeof(events), "bounded callback trace");
        events[eventCount++] = event;
        events[eventCount] = 0;
    }
}
}

// Count all owned C++ allocations and fail a selected allocation, including the
// throwing allocation in STM_StreamCreate. Use the process heap for storage.
void* operator new(std::size_t bytes)
{
    ++allocationAttempts;
    if (failAfter == 0) {
        failAfter = -1;
        throw std::bad_alloc();
    }
    if (failAfter > 0) --failAfter;
    void* memory = HeapAlloc(GetProcessHeap(), 0, bytes ? bytes : 1);
    if (!memory) throw std::bad_alloc();
    ++liveAllocations;
    return memory;
}
void operator delete(void* memory) noexcept
{
    if (!memory) return;
    if (tracing && memory == watchedStream) {
        const auto* stream = static_cast<STM_STREAM*>(memory);
        Require(stream->ref == 0 && stream->buffers == 0,
            "accessors and buffers released before stream deletion");
        Record('T');
    }
    if (tracing && memory == watchedStreamer) Record('X');
    --liveAllocations;
    Require(HeapFree(GetProcessHeap(), 0, memory) != FALSE, "free each allocation once");
}
void operator delete(void* memory, std::size_t) noexcept { ::operator delete(memory); }

TimeStamp AudioGetTime() { return 0x100000019ULL; }
void __cdecl FUN_004068E0(const char*, ...) {}
void Call_Back() {}

// The runner extracts these functions and private declarations verbatim from
// audplay.cpp. The complete production translation unit is also compiled.
#include "audio_streamer_lifecycle_under_test.h"

namespace {
int driverLocks;
int driverStops;

void RequireStandard(const AudioChannel& channel)
{
    Require(channel.Type == AUDIO_CHANNEL_TYPE_STD && !AudioChannelTaken(const_cast<AudioChannel*>(&channel)),
        "channel reservation released");
    Require(!channel.Data && !channel.CB_NextFrame && !channel.CB_NextSample
        && !channel.CB_SampleDone && !channel.CB_Stop && !channel.sample,
        "released channel has no streamer data, sample or callbacks");
}

int __fastcall DriverLock(AudioChannel*) { ++driverLocks; Record('L'); return 0; }
int __fastcall DriverUnlock(AudioChannel*) { --driverLocks; Record('U'); return 0; }
int __fastcall DriverStop(AudioChannel* channel)
{
    Require(driverLocks == 1, "driver stop runs inside driver lock");
    ++driverStops;
    Record('D');
    return channel->drvCBSampleDone(channel);
}

struct DeviceFixture {
    AudioDevice device{};
    AudioChannel channels[2]{};
    AudioChannelDriver driver{};
    AudioAttribs standard{};

    DeviceFixture()
    {
        ListInit(&device.channelList);
        AudioAttribsInit(&standard);
        audioStdChannelAttribs = &standard;
        driver.lock = DriverLock;
        driver.unlock = DriverUnlock;
        driver.stop = DriverStop;
        for (auto& channel : channels) {
            ListNodeInit(&channel.nd);
            audioChannelMakeStandard(&channel);
            channel.Device = &device;
            channel.driver = &driver;
            ListNodeInsert(&device.channelList, &channel.nd);
        }
        device.channels = device.maxChannels = 2;
    }

    ~DeviceFixture() { audioStdChannelAttribs = nullptr; }
};

void RequireEmpty(long allocations)
{
    Require(ListCountItems(&streams) == 0, "failed or destroyed streamer is absent from service list");
    Require(liveAllocations == allocations, "all owned allocations released");
    Require(driverLocks == 0, "balanced driver locks");
}

void CheckFailures(DeviceFixture& fixture)
{
    const long baseline = liveAllocations;
    const unsigned attempts = allocationAttempts;
    Require(!AudioStreamerCreate(nullptr, 0) && allocationAttempts == attempts,
        "null device returns without allocation");

    failAfter = 0;
    Require(!AudioStreamerCreate(&fixture.device, 0), "streamer allocation failure returns null");
    RequireEmpty(baseline);
    for (const auto& channel : fixture.channels) RequireStandard(channel);

    AudioDevice empty{};
    ListInit(&empty.channelList);
    Require(!AudioStreamerCreate(&empty, 0), "device with no channels returns null");
    RequireEmpty(baseline);

    for (int iteration = 0; iteration < 64; ++iteration) {
        failAfter = 1;
        Require(!AudioStreamerCreate(&fixture.device, 0), "stream allocation failure cleans reserved channel");
        RequireEmpty(baseline);
        for (const auto& channel : fixture.channels) RequireStandard(channel);

        auto* stream = AudioStreamerCreate(&fixture.device, 0);
        Require(stream && stream->channel == &fixture.channels[0], "failed reservation can be reused immediately");
        Require(stream->buffering == SECONDS(7) && ListCountItems(&streams) == 1,
            "successful create keeps minimum buffering and appends exactly once");
        Require(stream->channel->Data == stream && stream->channel->CB_NextFrame == streamNextFrame
            && stream->channel->CB_SampleDone == streamSampleDone && stream->channel->CB_Stop == streamStop,
            "success keeps the production callbacks and context");
        AudioStreamerDestroy(stream);
        RequireEmpty(baseline);
    }

    auto* first = AudioStreamerCreate(&fixture.device, SECONDS(10));
    auto* second = AudioStreamerCreate(&fixture.device, SECONDS(8));
    Require(first && second && first->buffering == SECONDS(10), "reserve all channels with explicit buffering");
    const long occupied = liveAllocations;
    Require(!AudioStreamerCreate(&fixture.device, 0), "channel exhaustion returns null");
    Require(liveAllocations == occupied && ListCountItems(&streams) == 2
        && first->channel->Data == first && second->channel->Data == second,
        "exhaustion preserves the existing streams and reservations");
    auto* freedChannel = first->channel;
    AudioStreamerDestroy(first);
    first = AudioStreamerCreate(&fixture.device, 0);
    Require(first && first->channel == freedChannel, "destroyed stream channel can be reserved again");
    AudioStreamerDestroy(first);
    AudioStreamerDestroy(second);
    RequireEmpty(baseline);
    std::puts("PASS: null device, empty/exhausted channels, both allocation failures, cleanup and 64 reuse cycles");
}

void CheckMusicBuffering(DeviceFixture& fixture)
{
    const long baseline = liveAllocations;
    // ThemeClass::Init_Themes reserves 20 seconds of music buffering.
    auto* stream = AudioStreamerCreate(&fixture.device, SECONDS(20));
    Require(stream != nullptr, "reserve the music stream channel");
    stream->channel->frameTime = 264;

    AudioFormat format{};
    format.Compression = AUDIO_COMPRESS_NONE;
    format.Channels = 2;
    format.SampleWidth = 2;
    format.Rate = 22050;
    AudioFormatUpdate(&format);
    Require(recalcBuffering(stream, stream->buffering, &format)
        && STM_StreamTotalBytes(stream->stream) == 1764000, "prime 20 seconds of 22.05 kHz stereo PCM");

    format.Rate = 44100;
    AudioFormatUpdate(&format);
    Require(recalcBuffering(stream, stream->buffering, &format)
        && STM_StreamTotalBytes(stream->stream) == 3528000 && stream->frame_size == 93139,
        "prime 20 seconds of 44.1 kHz stereo PCM without overflowing");
    const unsigned allocations = allocationAttempts;
    Require(recalcBuffering(stream, stream->buffering, &format) && allocationAttempts == allocations,
        "replay with the same format reuses the existing music buffer");

    Require(!recalcBuffering(stream, static_cast<TimeStamp>(-1), &format)
        && STM_StreamTotalBytes(stream->stream) == 3528000 && allocationAttempts == allocations,
        "reject an unrepresentable duration without changing the music buffer");
    format.BytesPerSecond = INT_MAX;
    Require(AudioFormatBytes(&format, SECONDS(1)) == INT_MAX
        && AudioFormatBytes(&format, SECONDS(1) + 1) == 0,
        "accept the largest representable byte count and reject larger results");

    AudioStreamerDestroy(stream);
    RequireEmpty(baseline);
    std::puts("PASS: 20-second music buffering, replay reuse and oversized duration rejection");
}

class MemoryFile final : public FileClass {
public:
    HANDLE readEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ~MemoryFile() override
    {
        RequireStandard(*watchedChannel);
        Record('F');
        CloseHandle(readEvent);
    }
    const char* File_Name() const override { return "memory"; }
    const char* Set_Name(const char*) override { return "memory"; }
    int Create() override { return 0; }
    int Delete() override { return 0; }
    bool Is_Available(int) override { return true; }
    bool Is_Open() const override { return true; }
    int Open(const char*, int) override { return 1; }
    int Open(int) override { return 1; }
    int Read(void* buffer, int size) override
    {
        std::memset(buffer, 0x5a, size);
        SetEvent(readEvent);
        return size;
    }
    int Seek(int, int) override { return 0; }
    int Size() override { return 8; }
    int Write(const void*, int) override { return 0; }
    void Close() override {}
    void Error(int, int, const char*) override {}
};

void RequireLiveResources(AudioChannel* channel)
{
    auto* stream = static_cast<AudioStreamer*>(channel->Data);
    Require(stream == watchedStreamer && stream->stream == watchedStream
        && stream->stream->ref == 2 && stream->in && stream->out && stream->file,
        "channel callbacks run before accessors, stream and file are released");
    Require(ListCountItems(&streams) == 0, "destroy unlinks before channel callbacks");
}

int __fastcall SampleDone(AudioChannel* channel)
{
    RequireLiveResources(channel);
    Require(driverLocks == 1, "sample completion runs under driver lock");
    Record('C');
    return streamSampleDone(channel);
}

int __fastcall Stop(AudioChannel* channel)
{
    RequireLiveResources(channel);
    Require(driverLocks == 0, "stream stop callback runs after driver unlock");
    auto* stream = static_cast<AudioStreamer*>(channel->Data);
    Require(stream->flags == 0 && stream->end_time_stamp == 0x100000019ULL,
        "completion clears playback flags and retains the full timestamp");
    Record('S');
    return streamStop(channel);
}

void CheckSuccessCleanup(DeviceFixture& fixture)
{
    const long baseline = liveAllocations;
    auto* stream = AudioStreamerCreate(&fixture.device, 0);
    Require(stream && STM_StreamCreateSBuffers(stream->stream, 2, 16, 0) == 2, "create buffered stream");
    stream->in = STM_StreamAcquireAccess(stream->stream, 0);
    stream->out = STM_StreamAcquireAccess(stream->stream, 1);
    Require(stream->in && stream->out, "acquire both stream accessors");
    auto* file = new MemoryFile;
    Require(file->readEvent != nullptr, "memory file read event");
    EnterCriticalSection(&streamLock);
    stream->file = file;
    stream->bytes_left = 8;
    stream->flags = AS_FILL;
    LeaveCriticalSection(&streamLock);
    Require(WaitForSingleObject(file->readEvent, 2000) == WAIT_OBJECT_0, "real streamer thread services appended stream");
    EnterCriticalSection(&streamLock);
    Require(stream->bytes_left == 0 && !(stream->flags & AS_FILL), "worker completes fill before teardown");
    stream->flags = AS_PAUSED;
    stream->pause.count = 1;
    LeaveCriticalSection(&streamLock);

    watchedStream = stream->stream;
    watchedStreamer = stream;
    watchedChannel = stream->channel;
    watchedChannel->CB_SampleDone = SampleDone;
    watchedChannel->CB_Stop = Stop;
    watchedChannel->Control.Status |= mAUDIO_CTRL_PAUSED;
    watchedChannel->sample = &stream->sample;
    eventCount = 0;
    tracing = true;
    AudioStreamerDestroy(stream);
    tracing = false;
    Require(std::strcmp(events, "LDCUSTFX") == 0,
        "preserve stop/completion/unlock/stop callback, stream, file and owner deletion order");
    RequireEmpty(baseline);
    RequireStandard(*watchedChannel);
    watchedStream = watchedStreamer = nullptr;
    watchedChannel = nullptr;
    std::puts("PASS: worker fill, callback ordering, accessor/buffer/file cleanup and channel reset");
}
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    static_assert(sizeof(void*) == 8);
    const long baseline = liveAllocations;
    DWORD initialHandles;
    Require(GetProcessHandleCount(GetCurrentProcess(), &initialHandles) != FALSE, "initial process handles");
    for (int iteration = 0; iteration < 3; ++iteration) {
        DeviceFixture fixture;
        Require(AudioStreamerInit() != 0, "start the real streamer thread");
        thread.interval = 1;
        if (iteration == 0) {
            CheckFailures(fixture);
            CheckMusicBuffering(fixture);
            CheckSuccessCleanup(fixture);
        }
        Require(AudioStreamerCreate(&fixture.device, 0) && AudioStreamerCreate(&fixture.device, 0),
            "leave live streams for service shutdown");
        HANDLE worker;
        Require(DuplicateHandle(GetCurrentProcess(), threadHandle, GetCurrentProcess(),
            &worker, 0, FALSE, DUPLICATE_SAME_ACCESS), "retain a worker observation handle");
        AudioStreamerDeinit();
        Require(!initialized && !threadCreated && thread.done, "worker finishes before service teardown");
        DWORD exitCode;
        Require(WaitForSingleObject(worker, 0) == WAIT_OBJECT_0
            && GetExitCodeThread(worker, &exitCode) && exitCode == 0,
            "shutdown joins a normally exited worker");
        Require(CloseHandle(worker), "close the worker observation handle");
        AudioStreamerDeinit();
        RequireEmpty(baseline);
        for (const auto& channel : fixture.channels) RequireStandard(channel);
    }
    DWORD finalHandles;
    Require(GetProcessHandleCount(GetCurrentProcess(), &finalHandles) && finalHandles == initialHandles,
        "repeated init/deinit has no handle leak");
    Require(driverStops == 1, "only the prepared paused stream invokes the hardware stop stub");
    std::puts("PASS: repeated create/destroy, worker shutdown, automatic stream cleanup and repeated deinit");
}
