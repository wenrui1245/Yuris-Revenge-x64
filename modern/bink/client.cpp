// SPDX-License-Identifier: GPL-3.0-or-later
#include "bridge.h"

#include <chrono>
#include <memory>
#include <objbase.h>
#include <string>
#include <vector>

namespace LegacyBink {
namespace {

thread_local std::string lastError;

struct Movie : BinkInfo {
    OwnedHandle process;
    OwnedHandle pipe;
    OwnedHandle event;
    const unsigned char* pixels{};
    std::uint32_t cachedFormat{};
    std::chrono::steady_clock::time_point nextWait{};
    bool decoded{};
    bool live = true;

    ~Movie()
    {
        pipe.Reset();
        if (process && WaitForSingleObject(process.Get(), 2000) == WAIT_TIMEOUT) {
            TerminateProcess(process.Get(), 1);
        }
        if (pixels) UnmapViewOfFile(pixels);
    }

    bool Start()
    {
        std::wstring path(32768, L'\0');
        const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (!length || length == path.size()) return false;
        path.resize(length);
        path.resize(path.find_last_of(L"\\") + 1);
        path += L"yr_bink_worker.exe";

        GUID guid{};
        wchar_t id[40]{};
        if (FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, id, 40)) return false;
        const std::wstring pipeName = std::wstring(L"\\\\.\\pipe\\yr-bink-") + id;
        pipe.Reset(CreateNamedPipeW(pipeName.c_str(),
            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
            1, 4096, 4096, 0, nullptr));
        if (!pipe) return false;

        SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
        OwnedHandle childPipe(CreateFileW(pipeName.c_str(), GENERIC_READ | GENERIC_WRITE,
            0, &inherit, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr));
        if (!childPipe) return false;

        event.Reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
        if (!event) return false;

        SIZE_T attributeBytes = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &attributeBytes);
        if (!attributeBytes) return false;
        std::vector<unsigned char> attributeStorage(attributeBytes);
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeStorage.data());
        if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &attributeBytes)) return false;
        HANDLE inherited = childPipe.Get();
        PROCESS_INFORMATION created{};
        std::wstring command = L"\"" + path + L"\" " + std::to_wstring(Handle_Value(inherited));
        const BOOL launched = UpdateProcThreadAttribute(startup.lpAttributeList, 0,
            PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &inherited, sizeof(inherited), nullptr, nullptr)
            && CreateProcessW(path.c_str(), command.data(), nullptr, nullptr, TRUE,
                EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW, nullptr, nullptr,
                &startup.StartupInfo, &created);
        DeleteProcThreadAttributeList(startup.lpAttributeList);
        if (!launched) return false;
        CloseHandle(created.hThread);
        process.Reset(created.hProcess);
        return true;
    }

    bool Transfer(void* buffer, DWORD size, bool writing)
    {
        auto* bytes = static_cast<unsigned char*>(buffer);
        while (size) {
            OVERLAPPED io{};
            io.hEvent = event.Get();
            ResetEvent(io.hEvent);
            DWORD count = 0;
            BOOL ok = writing ? WriteFile(pipe.Get(), bytes, size, &count, &io)
                              : ReadFile(pipe.Get(), bytes, size, &count, &io);
            if (!ok && GetLastError() == ERROR_IO_PENDING) {
                ok = GetOverlappedResultEx(pipe.Get(), &io, &count, 10000, FALSE);
                if (!ok) {
                    CancelIoEx(pipe.Get(), &io);
                    GetOverlappedResult(pipe.Get(), &io, &count, TRUE);
                }
            }
            if (!ok || !count) return false;
            bytes += count;
            size -= count;
        }
        return true;
    }

    bool Call(Request request, Reply& reply)
    {
        if (!live) return false;
        const bool received = Transfer(&request, sizeof(request), true)
            && Transfer(&reply, sizeof(reply), false) && reply.version == protocolVersion;
        if (!received || !reply.ok) {
            lastError = received ? reply.error : "Bink playback process stopped responding.";
            live = false;
            FrameNum = Frames;
            cachedFormat = 0;
            return false;
        }
        static_cast<BinkInfo&>(*this) = reply.info;
        return true;
    }

    bool Call(Request request)
    {
        Reply reply;
        return Call(request, reply);
    }

    bool Duplicate(HANDLE handle, std::uint32_t& value) const
    {
        HANDLE remote = nullptr;
        if (!DuplicateHandle(GetCurrentProcess(), handle, process.Get(), &remote, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
            return false;
        }
        value = Handle_Value(remote);
        return true;
    }
};

} // namespace

BinkInfo* Open(HANDLE file, std::uint64_t offset, HWND audioWindow)
{
    lastError.clear();
    if (!file || file == INVALID_HANDLE_VALUE) {
        lastError = "Could not open Bink movie file.";
        return nullptr;
    }
    auto movie = std::make_unique<Movie>();
    if (!movie->Start()) {
        lastError = "Could not start yr_bink_worker.exe beside the game executable.";
        return nullptr;
    }
    Request open{protocolVersion, Command::Open};
    open.b = static_cast<std::uint32_t>(offset);
    open.c = static_cast<std::uint32_t>(offset >> 32);
    open.d = Handle_Value(audioWindow);
    if (!movie->Duplicate(file, open.a)) {
        lastError = "Could not pass the movie file to the Bink playback process.";
        return nullptr;
    }
    if (!movie->Call(open)) return nullptr;

    const DWORD size = Frame_Size(*movie);
    OwnedHandle mapping(size ? CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, size, nullptr)
                             : nullptr);
    Request map{protocolVersion, Command::MapFrame};
    if (mapping) {
        movie->pixels = static_cast<const unsigned char*>(MapViewOfFile(mapping.Get(), FILE_MAP_READ, 0, 0, size));
    }
    if (!movie->pixels || !movie->Duplicate(mapping.Get(), map.a)) {
        lastError = "Could not create the shared Bink frame buffer.";
        return nullptr;
    }
    if (!movie->Call(map)) return nullptr;
    return movie.release();
}

void BinkClose(BinkInfo* movie)
{
    delete static_cast<Movie*>(movie);
}

void BinkSetVolume(BinkInfo* movie, int volume)
{
    if (movie) static_cast<Movie*>(movie)->Call({protocolVersion, Command::Volume, static_cast<std::uint32_t>(volume)});
}

void BinkPause(BinkInfo* movie, int pause)
{
    if (!movie) return;
    auto* player = static_cast<Movie*>(movie);
    player->nextWait = {};
    player->Call({protocolVersion, Command::Pause, static_cast<std::uint32_t>(pause)});
}

void BinkGoto(BinkInfo* movie, unsigned frame, int flags)
{
    if (!movie || frame < 1 || frame > movie->Frames) return;
    auto* player = static_cast<Movie*>(movie);
    player->decoded = false;
    player->cachedFormat = 0;
    player->nextWait = {};
    player->Call({protocolVersion, Command::Seek, frame, static_cast<std::uint32_t>(flags)});
}

int BinkWait(BinkInfo* movie)
{
    auto* player = static_cast<Movie*>(movie);
    if (!player || !player->live || std::chrono::steady_clock::now() < player->nextWait) return 1;
    Reply reply;
    if (!player->Call({protocolVersion, Command::Wait}, reply)) return 1;
    // The standalone movie loop polls continuously while it pumps window messages.
    if (reply.value) {
        player->nextWait = std::chrono::steady_clock::now() + std::chrono::milliseconds(1);
    }
    return reply.value;
}

void BinkDoFrame(BinkInfo* movie)
{
    if (!movie) return;
    auto* player = static_cast<Movie*>(movie);
    player->cachedFormat = 0;
    player->decoded = player->Call({protocolVersion, Command::Decode});
}

void BinkNextFrame(BinkInfo* movie)
{
    if (movie) static_cast<Movie*>(movie)->Call({protocolVersion, Command::Next});
}

const char* BinkGetError()
{
    return lastError.c_str();
}

const unsigned char* Frame_Pixels(BinkInfo* movie, std::uint32_t format)
{
    auto* player = static_cast<Movie*>(movie);
    if (!player || !player->live || !player->decoded) return nullptr;
    if (player->cachedFormat != format) {
        if (!player->Call({protocolVersion, Command::Copy, format})) return nullptr;
        player->cachedFormat = format;
    }
    return player->pixels;
}

} // namespace LegacyBink
