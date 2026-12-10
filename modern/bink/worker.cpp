// SPDX-License-Identifier: GPL-3.0-or-later
#include "protocol.h"

#include <cstdio>
#include <cwchar>
#include <dsound.h>
#include <string>

namespace LegacyBink {
namespace {

struct BinkApi {
    BinkInfo* (WINAPI *open)(const void*, unsigned);
    void (WINAPI *close)(BinkInfo*);
    int (WINAPI *wait)(BinkInfo*);
    int (WINAPI *decode)(BinkInfo*);
    void (WINAPI *next)(BinkInfo*);
    void (WINAPI *seek)(BinkInfo*, unsigned, int);
    int (WINAPI *pause)(BinkInfo*, int);
    int (WINAPI *volume)(BinkInfo*, int);
    int (WINAPI *copy)(BinkInfo*, void*, int, unsigned, unsigned, unsigned, unsigned);
    const char* (WINAPI *error)();
    void* (WINAPI *openDirectSound)(unsigned);
    int (WINAPI *setSoundSystem)(decltype(openDirectSound), unsigned);

    template<typename T>
    static bool Bind(HMODULE module, T& function, const char* name)
    {
        function = reinterpret_cast<T>(GetProcAddress(module, name));
        return function != nullptr;
    }

    bool Load(HMODULE module)
    {
        return Bind(module, open, "_BinkOpen@8")
            && Bind(module, close, "_BinkClose@4")
            && Bind(module, wait, "_BinkWait@4")
            && Bind(module, decode, "_BinkDoFrame@4")
            && Bind(module, next, "_BinkNextFrame@4")
            && Bind(module, seek, "_BinkGoto@12")
            && Bind(module, pause, "_BinkPause@8")
            && Bind(module, volume, "_BinkSetVolume@8")
            && Bind(module, copy, "_BinkCopyToBuffer@28")
            && Bind(module, error, "_BinkGetError@0")
            && Bind(module, openDirectSound, "_BinkOpenDirectSound@4")
            && Bind(module, setSoundSystem, "_BinkSetSoundSystem@8");
    }
};

struct Player {
    BinkApi api{};
    OwnedHandle file;
    BinkInfo* movie{};
    void* pixels{};
    IDirectSound* sound{};

    ~Player()
    {
        if (movie) api.close(movie);
        if (pixels) UnmapViewOfFile(pixels);
        if (sound) sound->Release();
    }

    const char* Execute(const Request& request, Reply& reply)
    {
        if (request.command == Command::Open && !movie) {
            file.Reset(Decode_Handle(request.a));
            LARGE_INTEGER offset{};
            offset.LowPart = request.b;
            offset.HighPart = static_cast<LONG>(request.c);
            if (!SetFilePointerEx(file.Get(), offset, nullptr, FILE_BEGIN)) {
                return "Could not seek to the Bink movie in the input file.";
            }
            if (request.d && SUCCEEDED(DirectSoundCreate(nullptr, &sound, nullptr))
                && SUCCEEDED(sound->SetCooperativeLevel(static_cast<HWND>(Decode_Handle(request.d)), DSSCL_NORMAL))) {
                reply.value = api.setSoundSystem(api.openDirectSound, reinterpret_cast<unsigned>(sound));
            }
            movie = api.open(file.Get(), 0x800000);
            if (!movie) {
                const char* error = api.error();
                return error && *error ? error : "BINKW32.DLL could not open the movie.";
            }
            return Frame_Size(*movie) ? nullptr : "Invalid Bink frame size or rate.";
        }
        if (!movie) return "No Bink movie is open.";

        switch (request.command) {
        case Command::MapFrame: {
            OwnedHandle mapping(Decode_Handle(request.a));
            if (pixels) return "The Bink frame buffer is already mapped.";
            pixels = MapViewOfFile(mapping.Get(), FILE_MAP_WRITE, 0, 0, Frame_Size(*movie));
            if (!pixels) return "Could not map the shared Bink frame buffer.";
            break;
        }
        case Command::Wait:
            reply.value = api.wait(movie);
            break;
        case Command::Decode:
            api.decode(movie);
            break;
        case Command::Next:
            api.next(movie);
            break;
        case Command::Seek:
            api.seek(movie, request.a, static_cast<int>(request.b));
            break;
        case Command::Pause:
            api.pause(movie, static_cast<int>(request.a));
            break;
        case Command::Volume:
            api.volume(movie, static_cast<int>(request.a));
            break;
        case Command::Copy:
            if (!pixels || (request.a != bgr32 && request.a != rgb555 && request.a != rgb565)) {
                return "Invalid Bink destination buffer or pixel format.";
            }
            api.copy(movie, pixels, movie->Width * 4, movie->Height, 0, 0, request.a | 0x80000000);
            break;
        default:
            return "Unknown Bink bridge command.";
        }
        return nullptr;
    }
};

bool Transfer(HANDLE pipe, void* buffer, DWORD size, bool writing)
{
    auto* bytes = static_cast<unsigned char*>(buffer);
    while (size) {
        DWORD count = 0;
        const BOOL ok = writing ? WriteFile(pipe, bytes, size, &count, nullptr)
                                : ReadFile(pipe, bytes, size, &count, nullptr);
        if (!ok || !count) return false;
        bytes += count;
        size -= count;
    }
    return true;
}

void Serve(HANDLE pipe, HMODULE module)
{
    Player player;
    const char* loadError = nullptr;
    if (!module) {
        loadError = "Could not load 32-bit BINKW32.DLL beside yr_bink_worker.exe.";
    } else if (!player.api.Load(module)) {
        loadError = "BINKW32.DLL is missing required legacy exports.";
    }
    Request request;
    while (Transfer(pipe, &request, sizeof(request), false)) {
        Reply reply;
        const char* error = loadError;
        if (request.version != protocolVersion) error = "Bink bridge protocol mismatch.";
        if (!error) error = player.Execute(request, reply);
        if (error) {
            reply.ok = 0;
            std::snprintf(reply.error, sizeof(reply.error), "%s", error);
        } else if (player.movie) {
            reply.info = *player.movie;
        }
        if (!Transfer(pipe, &reply, sizeof(reply), true) || error) break;
    }
}

} // namespace
} // namespace LegacyBink

int wmain(int argc, wchar_t** argv)
{
    if (argc != 2) return 1;
    wchar_t* end = nullptr;
    auto handleValue = std::wcstoul(argv[1], &end, 10);
    if (!handleValue || *end) return 1;
    LegacyBink::OwnedHandle pipe(LegacyBink::Decode_Handle(handleValue));
    if (GetFileType(pipe.Get()) != FILE_TYPE_PIPE) return 1;

    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length == path.size()) return 1;
    path.resize(length);
    path.resize(path.find_last_of(L"\\") + 1);
    path += L"BINKW32.DLL";
    HMODULE module = LoadLibraryExW(path.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    LegacyBink::Serve(pipe.Get(), module);
    if (module) FreeLibrary(module);
    return 0;
}
