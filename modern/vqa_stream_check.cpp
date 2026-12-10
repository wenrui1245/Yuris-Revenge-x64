// SPDX-License-Identifier: GPL-3.0-or-later
#include "vqa_file_stream.h"
#include "vqa_loop_cache.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <windows.h>

#include "vqalib/vqaplayp.h"

long __cdecl Disk_VQA_Stream_Handler(VQAHandle* vqa, long action, void* buffer, long length);

namespace {

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

constexpr long fileStart = 0x10000000;
constexpr int bytesPerFrame = 6;
constexpr std::array<unsigned char, 24> movie{
    1, 2, 3, 4, 5, 6, 11, 12, 13, 14, 15, 16,
    21, 22, 23, 24, 25, 26, 31, 32, 33, 34, 35, 36
};

struct Source {
    long cursor = fileStart;
    int seeks{};
    int reads{};
    bool failRead{};
    bool failSeek{};
};

Source source;

long __cdecl File_Stream(VQAHandle*, long action, void* buffer, long length)
{
    constexpr auto end = fileStart + static_cast<long>(movie.size());
    switch (action) {
    case VQACMD_SEEK:
        ++source.seeks;
        if (source.failSeek || buffer || length < fileStart || length > end) return 1;
        source.cursor = length;
        return 0;
    case VQACMD_READ:
        ++source.reads;
        if (length < 0 || length > end - source.cursor) return 1;
        if (source.failRead) {
            // Simulate an incomplete read that has already advanced the backing stream.
            if (length != 0) *static_cast<unsigned char*>(buffer) = movie[source.cursor++ - fileStart];
            return 1;
        }
        std::memcpy(buffer, movie.data() + (source.cursor - fileStart), length);
        source.cursor += length;
        return 0;
    case VQACMD_SIZE:
        *static_cast<long*>(buffer) = end;
        return 0;
    default:
        return 1;
    }
}

struct CacheAllocation {
    char* address{};

    CacheAllocation()
    {
#ifdef _WIN64
        for (std::uintptr_t high : {2, 3, 4, 5}) {
            address = static_cast<char*>(VirtualAlloc(reinterpret_cast<void*>(high << 32), 32,
                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (address) break;
        }
#else
        address = static_cast<char*>(VirtualAlloc(nullptr, 32, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
#endif
        Require(address != nullptr, "allocate the cache buffer");
        std::memset(address, 0xcc, 32);
    }

    ~CacheAllocation()
    {
        VirtualFree(address, 0, MEM_RELEASE);
    }
};

struct TestMovie {
    CacheAllocation memory;
    std::array<long, 4> table{};
    VQAHandleP vqa{};

    explicit TestMovie(int capacity)
    {
        source = {};
        for (int frame = 0; frame < static_cast<int>(table.size()); ++frame) {
            table[frame] = static_cast<long>(((fileStart + frame * bytesPerFrame) >> 1) | VQAFINF_KEY);
        }
        vqa.Config.StreamHandler = File_Stream;
        vqa.Config.OptionFlags = VQAOPTF_LOOPS;
        vqa.AltBufferFlags = VQAABUFF_ALTLOOP;
        vqa.Foff = table.data();
        vqa.NumFrames = table.size();
        vqa.StopFrame = table.size() - 1;
        vqa.LoopID = 1;
        vqa.LoopEndFrameMode2 = vqa.StopFrame;
        VqaStreams::Reset_Loop_Cache(vqa);
        vqa.LoopCache.Ptr = memory.address;
        vqa.LoopCache.Size = capacity;
    }

    long Prepare(long frame)
    {
        vqa.Config.StreamHandler = File_Stream;
        vqa.Loader.CurFrameNum = frame;
        return VqaStreams::Prepare_Frame_Stream(vqa);
    }

    long Stream(long action, void* buffer, long length)
    {
        return vqa.Config.StreamHandler(reinterpret_cast<VQAHandle*>(&vqa), action, buffer, length);
    }
};

void Check_Loop_And_Fallback()
{
    TestMovie clip(12);
    auto& cache = clip.vqa.LoopCache;
    Require(clip.Prepare(0) == VQAERR_NONE && cache.Bytes == 6 && cache.Min == 0 && cache.Max == 0,
        "cache the first complete frame using its tagged file-table offset");
    unsigned char first[2]{};
    Require(clip.Stream(VQACMD_READ, first, 2) == 0 && first[0] == 1 && first[1] == 2
        && source.reads == 1, "read frame bytes from native memory");
    Require(clip.Stream(VQACMD_SEEK, reinterpret_cast<void*>(SEEK_CUR), -3) != 0
        && clip.Stream(VQACMD_READ, first, -1) != 0
        && clip.Stream(VQACMD_READ, first, 5) != 0 && cache.Offset == 2,
        "reject invalid cache reads and seeks without moving the cursor");
    Require(clip.Stream(VQACMD_SEEK, nullptr, fileStart + 3) == 0 && cache.Offset == 3,
        "seek by a file offset within the cached slice");

    clip.vqa.Flags |= VQADATF_LSLEEP;
    Require(clip.Prepare(0) == VQAERR_NONE && cache.Offset == 3
        && clip.Stream(VQACMD_READ, first, 2) == 0 && first[0] == 4 && first[1] == 5
        && source.reads == 1, "resume a suspended cached frame from its saved cursor");
    clip.vqa.Flags &= ~VQADATF_LSLEEP;

    Require(clip.Prepare(1) == VQAERR_NONE && cache.Bytes == 12 && cache.Max == 1
        && clip.Stream(VQACMD_READ, first, 2) == 0 && first[0] == 11
        && static_cast<unsigned char>(clip.memory.address[12]) == 0xcc,
        "append a frame at the committed end and permit an exact-capacity fill");
    const int seeksAfterFill = source.seeks;
    clip.vqa.Config.StreamHandler = File_Stream;
    Require(VqaStreams::Seek_Loop_Frame(clip.vqa, 0) == VQAERR_NONE && clip.Prepare(0) == VQAERR_NONE
        && clip.Stream(VQACMD_READ, first, 2) == 0 && first[0] == 1
        && clip.Prepare(1) == VQAERR_NONE && source.seeks == seeksAfterFill && source.reads == 2,
        "replay cached frames without seeking or reading the backing stream");

    source.cursor = fileStart + 1;
    Require(clip.Prepare(2) == VQAERR_NONE && clip.vqa.Config.StreamHandler == File_Stream
        && cache.Offset == -1 && source.cursor == fileStart + 12
        && clip.Stream(VQACMD_READ, first, 2) == 0 && first[0] == 21,
        "reposition a stale backing cursor before serving a cache miss");
    clip.vqa.Flags |= VQADATF_LSLEEP;
    const int seeksAfterFallback = source.seeks;
    Require(clip.Prepare(2) == VQAERR_NONE && clip.Stream(VQACMD_READ, first, 2) == 0 && first[0] == 23
        && source.seeks == seeksAfterFallback, "resume the same frame after a disk read without rewinding it");
}

void Check_Loop_Change_And_Retry()
{
    TestMovie clip(12);
    auto& cache = clip.vqa.LoopCache;
    source.failSeek = true;
    Require(clip.Prepare(0) == VQAERR_SEEK && source.reads == 0 && cache.Bytes == 0,
        "do not read or publish data after a failed seek");
    source.failSeek = false;
    source.failRead = true;
    Require(clip.Prepare(0) == VQAERR_READ && cache.Bytes == 0 && cache.Max == -1
        && source.cursor == fileStart + 1, "an incomplete read does not publish a frame");
    source.failRead = false;
    Require(clip.Prepare(0) == VQAERR_NONE && cache.Bytes == 6 && cache.Max == 0,
        "retry a short read from the original frame position");

    clip.vqa.Config.StreamHandler = File_Stream;
    clip.vqa.LoopID++;
    clip.vqa.LoopStartFrame0 = 2;
    Require(VqaStreams::Seek_Loop_Frame(clip.vqa, 2) == VQAERR_NONE && source.cursor == fileStart + 12
        && clip.Prepare(2) == VQAERR_NONE && cache.Min == 2 && cache.Max == 2 && cache.Bytes == 6
        && clip.Prepare(3) == VQAERR_NONE && cache.Max == 3 && cache.Bytes == 12,
        "switch cache range and use the file size for the final frame");
    std::array<unsigned char, 6> last{};
    Require(clip.Stream(VQACMD_READ, last.data(), last.size()) == 0 && last.front() == 31 && last.back() == 36,
        "read the final frame up to the backing stream boundary");
}

void Check_Invalidation()
{
    TestMovie clip(12);
    Require(clip.Prepare(0) == VQAERR_NONE && clip.vqa.LoopCache.Bytes == 6,
        "start playback from the cache");
    VqaStreams::Reset_Loop_Cache(clip.vqa);
    clip.vqa.Config.OptionFlags = 0;
    source.cursor = fileStart + 1;
    Require(clip.Prepare(1) == VQAERR_NONE && clip.vqa.Config.StreamHandler == File_Stream
        && source.cursor == fileStart + 6 && clip.vqa.LoopCache.Offset == -1,
        "resetting the cache preserves the need to reposition a stale file cursor");
}

template<class Command>
void Check_File_Commands(Command command, long size)
{
    long reportedSize = -1;
    unsigned char byte = 0;
    auto* relative = reinterpret_cast<void*>(SEEK_CUR);
    auto* end = reinterpret_cast<void*>(SEEK_END);

    Require(command(VQACMD_SIZE, &reportedSize, 0) == 0 && reportedSize == size,
        "report the stream size with the VQA long ABI");
    Require(command(VQACMD_SEEK, nullptr, 3) == 0 && command(VQACMD_SEEK, nullptr, 0) == 0
        && command(VQACMD_READ, &byte, 1) == 0 && byte == movie.front(),
        "allow rewinding the file to byte zero");
    Require(command(VQACMD_SEEKPEEK, relative, 2) == 0 && command(VQACMD_READ, &byte, 1) == 0
        && byte == movie[3], "forward peek verifies the last skipped byte");
    Require(command(VQACMD_SEEKPEEK, relative, -2) == 0 && command(VQACMD_SEEKPEEK, relative, 0) == 0
        && command(VQACMD_READ, &byte, 1) == 0 && byte == movie[2],
        "backward and zero-distance peeks leave the destination byte unread");
    Require(command(VQACMD_SEEK, end, -1) == 0 && command(VQACMD_READ, &byte, 1) == 0
        && byte == movie[size - 1], "seek from the stream boundary");
    Require(command(VQACMD_SEEK, end, 1) != 0 && command(VQACMD_SEEKPEEK, relative, 0) != 0
        && command(VQACMD_READ, &byte, 1) != 0, "reject reads and peeks past the end");
    Require(command(VQACMD_SEEK, nullptr, size - 1) == 0 && command(VQACMD_SEEKPEEK, relative, 1) == 0
        && command(VQACMD_READ, &byte, 1) != 0, "a positive peek can consume the final byte");
    Require(command(VQACMD_SEEK, nullptr, 0) == 0 && command(VQACMD_SEEK, relative, -1) != 0
        && command(VQACMD_READ, &byte, -1) != 0 && command(VQACMD_READ, nullptr, 1) != 0
        && command(VQACMD_READ, &byte, 1) == 0 && byte == movie.front(),
        "invalid requests leave the read cursor at the beginning");
#ifdef _WIN64
    auto* invalidOrigin = reinterpret_cast<void*>(std::uintptr_t{1} << 32);
    Require(command(VQACMD_SEEK, invalidOrigin, 0) != 0,
        "reject a 64-bit origin whose low word encodes SEEK_SET");
#endif
}

void Check_Disk_And_Memory_Streams()
{
    unsigned long position = 0;
    VqaStreams::Memory_Stream cached{movie.data(), bytesPerFrame, position};
    Check_File_Commands([&](long action, void* buffer, long length) {
        return VqaStreams::Read_Only_Command(cached, action, buffer, length);
    }, bytesPerFrame);

    struct Temporary_File {
        char path[MAX_PATH]{};
        ~Temporary_File() { if (path[0]) DeleteFileA(path); }
    } file;
    char directory[MAX_PATH]{};
    const DWORD length = GetTempPathA(MAX_PATH, directory);
    Require(length != 0 && length < MAX_PATH && GetTempFileNameA(directory, "vqa", 0, file.path),
        "create a temporary stream file");
    std::FILE* output = nullptr;
    Require(fopen_s(&output, file.path, "wb") == 0, "open the temporary stream file");
    const auto written = std::fwrite(movie.data(), 1, movie.size(), output);
    const auto closed = std::fclose(output);
    Require(written == movie.size() && closed == 0, "write the temporary stream file");

    VQAHandleP vqa{};
    vqa.Config.StreamFileHandle = -1;
    auto* handle = reinterpret_cast<VQAHandle*>(&vqa);
    auto command = [&](long action, void* buffer, long length) {
        return Disk_VQA_Stream_Handler(handle, action, buffer, length);
    };
    Require(command(VQACMD_OPEN, file.path, 0) == 0, "open the default VQA disk stream");
    try {
        Check_File_Commands(command, static_cast<long>(movie.size()));
    } catch (...) {
        command(VQACMD_CLOSE, nullptr, 0);
        throw;
    }
    Require(command(VQACMD_CLOSE, nullptr, 0) == 0 && vqa.Config.StreamFileHandle == -1,
        "close and invalidate the disk descriptor");
    Require(DeleteFileA(file.path) && command(VQACMD_OPEN, file.path, 0) != 0
        && vqa.Config.StreamFileHandle == -1, "failed disk opens do not leave an open descriptor");
    file.path[0] = '\0';
}

} // namespace

int main()
{
    try {
        Check_Loop_And_Fallback();
        Check_Loop_Change_And_Retry();
        Check_Invalidation();
        Check_Disk_And_Memory_Streams();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
