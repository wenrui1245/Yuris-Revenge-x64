// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "cstream.h"
#include "persiststream.h"
#include "saveformat.h"
#include "savever.h"
#include "save_file.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>

ULONG COMRefCount = 0;
EXTERN_C const IID IID_ILinkStream = {0x0D5CD78E, 0x6470, 0x11D2, {0x9B, 0x74, 0x00, 0x10, 0x4B, 0x97, 0x2F, 0xE8}};
EXTERN_C const IID IID_ISwizzle = {0x59D55098, 0xFDD8, 0x4806, {0xA7, 0x0C, 0x6A, 0x82, 0x15, 0x02, 0x5B, 0xDF}};

void Require(bool result, const char *message)
{
    if (!result) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

// A self-made native object graph, using the engine's record and stream code.
// It deliberately contains no game assets or claims to model a full scenario.
struct Node { Node *next; int value; };
struct Graph {
    Node first{}, second{};
    DynamicVectorClass<Node*> references;
};
constexpr ULONG TailSize = 150013; // Cross several compressed block boundaries.
std::array<unsigned char, TailSize> Tail()
{
    std::array<unsigned char, TailSize> data;
    unsigned seed = 42;
    for (auto &byte : data) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; byte = static_cast<unsigned char>(seed); }
    return data;
}

class SaveFixture {
    std::string directory;
public:
    std::string name;
    std::wstring path;
    SaveFixture() {
        char root[MAX_PATH], folder[MAX_PATH];
        Require(GetTempPathA(MAX_PATH, root) && GetTempFileNameA(root, "YRR", 0, folder), "temporary save path");
        Require(DeleteFileA(folder) && CreateDirectoryA(folder, nullptr), "temporary save directory");
        directory = folder;
        name = directory + "\\" + std::string(90, 'x') + ".sav";
        Require(NativeSave::FilePath(name.c_str(), path) == S_OK, "native save path");
    }
    ~SaveFixture() { DeleteFileW(path.c_str()); RemoveDirectoryA(directory.c_str()); }
};

HRESULT Save(const SaveFixture &file, int version = SaveFormat::Version,
    unsigned layout = SaveFormat::Layout, bool missing = false, bool abort = false)
{
    NativeSave::PendingFile pending;
    HRESULT result = pending.Prepare(file.name.c_str());
    if (FAILED(result)) return result;
    IStoragePtr storage;
    result = StgCreateDocfile(pending.Path(), STGM_CREATE | STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, &storage);
    if (FAILED(result)) return result;
    SaveVersionInfo metadata;
    metadata.Set_Version(version);
    metadata.Set_Internal_Version(layout);
    metadata.Set_Scenario_Description(L"self-made x64 reference graph");
    result = metadata.Save(storage);
    if (FAILED(result)) return result;
    IStreamPtr contents;
    result = storage->CreateStream(L"CONTENTS", STGM_CREATE | STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, 0, &contents);
    if (FAILED(result)) return result;
    CStreamClass writer;
    result = writer.Link_Stream(contents);
    if (FAILED(result)) return result;
    Node first{}, second{};
    first = {&second, 21}; second = {&first, 34};
    if (missing) second.next = reinterpret_cast<Node*>(0x123400000005ULL);
    DynamicVectorClass<Node*> references;
    if (!references.Add(&second) || !references.Add(&first) || !references.Add(&second) || !references.Add(nullptr)) return E_OUTOFMEMORY;
    // References precede their object announcements, as they can in game saves.
    result = Save_Reference_Vector(&writer, references);
    if (SUCCEEDED(result)) result = Write_Native_Object(&writer, &first, sizeof(first));
    if (SUCCEEDED(result)) result = Write_Native_Object(&writer, &second, sizeof(second));
    auto tail = Tail();
    if (SUCCEEDED(result)) result = Write_Exact(&writer, tail.data(), static_cast<ULONG>(tail.size()));
    if (FAILED(result)) return result;
    result = writer.Unlink_Stream(nullptr);
    if (FAILED(result)) return result;
    contents.Release();
    result = storage->Commit(0);
    if (FAILED(result)) return result;
    storage.Release();
    if (abort) return STG_E_MEDIUMFULL;
    return pending.Publish();
}

HRESULT Load(const std::wstring &path, Graph &graph, unsigned &objectReads)
{
    // Keep this scope alive until every queued slot has been resolved or discarded.
    SwizzleLoadScope scope;
    objectReads = 0;
    IStoragePtr storage;
    HRESULT result = StgOpenStorage(path.c_str(), nullptr, STGM_READ | STGM_SHARE_DENY_WRITE, nullptr, 0, &storage);
    if (FAILED(result)) return result;
    SaveVersionInfo metadata;
    result = metadata.Load(storage);
    if (FAILED(result)) return result;
    if (!SaveFormat::Accepts(metadata.Get_Version(), metadata.Get_Internal_Version())) return STG_E_OLDFORMAT;
    IStreamPtr contents;
    result = storage->OpenStream(L"CONTENTS", nullptr, STGM_READ | STGM_SHARE_EXCLUSIVE, 0, &contents);
    if (FAILED(result)) return result;
    CStreamClass reader;
    result = reader.Link_Stream(contents);
    if (FAILED(result)) return result;
    result = Load_Reference_Vector(&reader, graph.references);
    if (SUCCEEDED(result)) { ++objectReads; result = Read_Native_Object(&reader, &graph.first, sizeof(Node)); }
    if (SUCCEEDED(result)) Swizzle_Pointer(&graph.first.next);
    if (SUCCEEDED(result)) { ++objectReads; result = Read_Native_Object(&reader, &graph.second, sizeof(Node)); }
    if (SUCCEEDED(result)) Swizzle_Pointer(&graph.second.next);
    std::array<unsigned char, TailSize> tail{};
    if (SUCCEEDED(result)) result = Read_Exact(&reader, tail.data(), static_cast<ULONG>(tail.size()));
    if (SUCCEEDED(result) && tail != Tail()) result = STG_E_INVALIDHEADER;
    HRESULT unlinked = reader.Unlink_Stream(nullptr);
    if (FAILED(result)) return result;
    if (FAILED(unlinked)) return unlinked;
    return Swizzler.Reset();
}

void CheckGraph(Graph &graph)
{
    Require(graph.first.value == 21 && graph.second.value == 34, "native scalar roundtrip");
    Require(graph.first.next == &graph.second && graph.second.next == &graph.first, "native cyclic reference roundtrip");
    Require(graph.references.Count() == 4 && graph.references[0] == &graph.second && graph.references[1] == &graph.first &&
        graph.references[2] == &graph.second && graph.references[3] == nullptr, "forward, alias and null references restored");
}

void TruncateContents(const SaveFixture &file, ULONGLONG size)
{
    IStoragePtr storage;
    Require(StgOpenStorage(file.path.c_str(), nullptr, STGM_READWRITE | STGM_SHARE_EXCLUSIVE, nullptr, 0, &storage) == S_OK, "open save to truncate contents");
    IStreamPtr contents;
    Require(storage->OpenStream(L"CONTENTS", nullptr, STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, &contents) == S_OK, "open compressed contents");
    ULARGE_INTEGER length{}; length.QuadPart = size;
    Require(contents->SetSize(length) == S_OK, "truncate contents");
    contents.Release();
    Require(storage->Commit(0) == S_OK, "commit truncated contents");
}

void CheckFreshProcess(const SaveFixture &file)
{
    wchar_t executable[MAX_PATH];
    DWORD length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
    Require(length && length < MAX_PATH, "test executable path");
    std::wstring command = std::wstring(L"\"") + executable + L"\" --load-fixture \"" + file.path + L"\"";
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    Require(CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process), "start fresh save reader");
    DWORD waited = WaitForSingleObject(process.hProcess, 10000);
    DWORD exitCode = 1;
    bool exited = waited == WAIT_OBJECT_0 && GetExitCodeProcess(process.hProcess, &exitCode);
    CloseHandle(process.hThread); CloseHandle(process.hProcess);
    Require(exited && exitCode == 0, "fresh process restores saved graph");
}

int wmain(int argc, wchar_t **argv)
{
    static_assert(sizeof(void*) == 8);
    Require(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)), "initialize COM");
    if (argc == 3 && wcscmp(argv[1], L"--load-fixture") == 0) {
        Graph graph;
        unsigned reads;
        Require(Load(argv[2], graph, reads) == S_OK && reads == 2, "fresh process reopens save");
        CheckGraph(graph);
        CoUninitialize();
        return 0;
    }
    {
        SaveFixture file;
        unsigned reads;
        Require(Save(file) == S_OK, "publish native save");
        CheckFreshProcess(file);
        Graph first;
        Require(Load(file.path, first, reads) == S_OK && reads == 2, "reopen native save");
        CheckGraph(first);
        Require(Save(file, SaveFormat::Version, SaveFormat::Layout, false, true) == STG_E_MEDIUMFULL, "abort replacement");
        Graph preserved;
        Require(Load(file.path, preserved, reads) == S_OK, "aborted save preserves published file");
        CheckGraph(preserved);
        for (auto [version, layout] : {std::pair{1, 178328U}, std::pair{2, 0x64000001U}, std::pair{3, SaveFormat::Layout}}) {
            Require(Save(file, version, layout) == S_OK, "publish incompatible fixture");
            Graph rejected;
            Require(Load(file.path, rejected, reads) == STG_E_OLDFORMAT && reads == 0, "reject incompatible metadata before object reads");
        }
        Require(Save(file, SaveFormat::Version, SaveFormat::Layout, true) == S_OK, "publish unresolved fixture");
        Graph unresolved;
        Require(FAILED(Load(file.path, unresolved, reads)) && reads == 2, "reject unresolved object graph");
        Require(unresolved.first.next == nullptr && unresolved.second.next == nullptr && unresolved.references[0] == nullptr, "failed resolution publishes no partial references");
        for (ULONGLONG size : {0ULL, 1ULL, 7ULL, 8ULL, 9ULL, 32ULL}) {
            Require(Save(file) == S_OK, "publish truncation fixture");
            TruncateContents(file, size);
            Graph rejected;
            Require(FAILED(Load(file.path, rejected, reads)), "reject truncated compressed contents");
        }
        Require(Save(file) == S_OK, "publish missing contents fixture");
        {
            IStoragePtr storage;
            Require(StgOpenStorage(file.path.c_str(), nullptr, STGM_READWRITE | STGM_SHARE_EXCLUSIVE, nullptr, 0, &storage) == S_OK, "open missing contents fixture");
            Require(storage->DestroyElement(L"CONTENTS") == S_OK && storage->Commit(0) == S_OK, "remove contents");
        }
        Graph absent;
        Require(FAILED(Load(file.path, absent, reads)) && reads == 0, "reject missing contents before object reads");
        {
            HANDLE invalid = CreateFileW(file.path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            Require(invalid != INVALID_HANDLE_VALUE, "open invalid container fixture");
            DWORD written;
            const char bytes[] = "bad save";
            Require(WriteFile(invalid, bytes, sizeof(bytes), &written, nullptr) && written == sizeof(bytes), "write invalid container");
            CloseHandle(invalid);
        }
        Graph invalid;
        Require(FAILED(Load(file.path, invalid, reads)) && reads == 0, "reject invalid compound file before object reads");
        // Truncate late enough that both object mappings and reference slots are queued.
        Require(Save(file) == S_OK, "publish late truncation fixture");
        TruncateContents(file, 70000);
        Graph incomplete;
        Require(FAILED(Load(file.path, incomplete, reads)) && reads == 2, "reject late stream failure");
        incomplete.first.next = &incomplete.first;
        Require(Swizzler.Reset() == S_OK && incomplete.first.next == &incomplete.first, "failed load discards stale queued slots");
        Require(Save(file) == S_OK && Load(file.path, incomplete, reads) == S_OK, "valid load succeeds after failed load");
        CheckGraph(incomplete);
        Require(COMRefCount == 0, "compressed stream interfaces balanced");
    }
    CoUninitialize();
    std::puts("x64 save file roundtrip: metadata, compressed graph, cycles, aliases, version rejection, abort and failure cleanup passed");
}
