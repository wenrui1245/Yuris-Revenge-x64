// SPDX-License-Identifier: GPL-3.0-or-later
#include "extension_host.h"
#include "extension_discovery.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
void Require(bool ok, const char* message)
{
    if (!ok) { std::fprintf(stderr, "FAIL autoload: %s\n", message); std::exit(1); }
}
template<class T> void Put(std::vector<unsigned char>& bytes, size_t offset, const T& value)
{
    Require(offset <= bytes.size() && sizeof(value) <= bytes.size() - offset, "fixture bounds");
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}
std::vector<unsigned char> Fixture()
{
    std::vector<unsigned char> bytes(2048);
    IMAGE_DOS_HEADER dos{}; dos.e_magic = IMAGE_DOS_SIGNATURE; dos.e_lfanew = 128;
    Put(bytes, 0, dos);
    Put(bytes, 128, DWORD(IMAGE_NT_SIGNATURE));
    IMAGE_FILE_HEADER file{};
    file.Machine = IMAGE_FILE_MACHINE_AMD64; file.NumberOfSections = 1;
    file.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64); file.Characteristics = IMAGE_FILE_DLL;
    Put(bytes, 132, file);
    IMAGE_OPTIONAL_HEADER64 optional{};
    optional.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC; optional.SizeOfHeaders = 512;
    optional.NumberOfRvaAndSizes = IMAGE_NUMBEROF_DIRECTORY_ENTRIES;
    optional.DataDirectory[0] = {0x1100, 0x100};
    Put(bytes, 152, optional);
    IMAGE_SECTION_HEADER section{};
    section.VirtualAddress = 0x1000; section.SizeOfRawData = 1536; section.PointerToRawData = 512;
    section.Characteristics = IMAGE_SCN_MEM_EXECUTE;
    Put(bytes, 152 + sizeof(optional), section);
    IMAGE_EXPORT_DIRECTORY exports{};
    exports.NumberOfNames = exports.NumberOfFunctions = 1;
    exports.AddressOfNames = 0x1200; exports.AddressOfNameOrdinals = 0x1210; exports.AddressOfFunctions = 0x1220;
    Put(bytes, 0x300, exports);
    Put(bytes, 0x400, DWORD(0x1230)); Put(bytes, 0x410, WORD(0)); Put(bytes, 0x420, DWORD(0x1000));
    const char name[] = YR_EXTENSION_QUERY_EXPORT;
    std::memcpy(bytes.data() + 0x430, name, sizeof(name));
    return bytes;
}
void CheckImages()
{
    auto valid = Fixture();
    auto accept = [](const auto& bytes) { return GameExtensions::Discovery::Image(bytes.data(), bytes.size()).IsExtension(); };
    Require(accept(valid), "recognize direct AMD64 query export");
    for (size_t size : {size_t(0), size_t(63), size_t(127), size_t(151), size_t(511), size_t(1024)}) {
        auto truncated = valid; truncated.resize(size);
        Require(!accept(truncated), "reject truncated PE structures and export arrays");
    }
    auto reject = [&](auto mutation, const char* reason) { auto bytes = valid; mutation(bytes); Require(!accept(bytes), reason); };
    reject([](auto& b) { Put(b, 0, WORD(0)); }, "reject non-PE file");
    reject([](auto& b) { Put(b, 60, LONG(-1)); }, "reject negative NT offset");
    reject([](auto& b) { Put(b, 60, LONG(0x7fffffff)); }, "reject out-of-range NT offset");
    reject([](auto& b) { Put(b, 132, WORD(IMAGE_FILE_MACHINE_I386)); }, "reject x86 DLL");
    reject([](auto& b) { Put(b, 150, WORD(0)); }, "reject executable renamed DLL");
    reject([](auto& b) { Put(b, 152, WORD(IMAGE_NT_OPTIONAL_HDR32_MAGIC)); }, "reject PE32 optional header");
    reject([](auto& b) { Put(b, 134, WORD(0xffff)); }, "reject section table overflow");
    reject([](auto& b) { Put(b, 0x400, DWORD(0xfffffff8)); }, "reject invalid name RVA");
    reject([](auto& b) { Put(b, 0x410, WORD(1)); }, "reject invalid ordinal");
    reject([](auto& b) { Put(b, 0x420, DWORD(0x1101)); }, "reject forwarded query export");
    reject([](auto& b) { Put(b, 0x420, DWORD(0)); }, "reject missing function");
    reject([](auto& b) { b[0x430] = 'Z'; }, "require exact query export");
    reject([](auto& b) { Put(b, 152 + sizeof(IMAGE_OPTIONAL_HEADER64) + 36, DWORD(0)); }, "reject non-executable query RVA");
    reject([](auto& b) { Put(b, 0x300 + 24, DWORD(0xffffffff)); }, "reject oversized export name table");
    std::puts("PASS bounded AMD64 export inspection, malformed PE and forwarder rejection");
}
void __cdecl Record(void* context, const char* message)
{
    auto& log = *static_cast<std::vector<std::string>*>(context);
    log.emplace_back(message);
}
int Child(int expected, bool rollback)
{
    SetEnvironmentVariableW(L"YR_AUTOLOAD_PROBE_EXECUTED", nullptr);
    std::vector<std::string> log;
    GameExtensions::Module module(Record, &log);
    module.Load_Configured();
    const auto revision = module.ServiceRevision();
    if (expected) {
        module.Load_Configured();
        Require(module.ServiceRevision() == revision, "do not replace an active group or rescan it");
    }
    module.After_Logic(17);
    int observed = 0;
    bool recovered = false;
    for (const auto& item : log) {
        if (item == "sample extension observed frame 17") ++observed;
        if (item == "Native extension group rolled back; retrying primary only") recovered = true;
    }
    Require(observed == expected, "expected active plugin count");
    Require(recovered == rollback, "expected deterministic primary rollback");
    Require(!GetEnvironmentVariableW(L"YR_AUTOLOAD_PROBE_EXECUTED", nullptr, 0), "ordinary DLL must not run DllMain");
    module.Stop();
    Require(!GetModuleHandleW(L"a-extension.DLL") && !GetModuleHandleW(L"b-extension.dll"), "release discovered DLLs");
    return 0;
}
struct Scratch {
    std::filesystem::path root, folder;
    std::vector<std::filesystem::path> files;
    Scratch() {
        wchar_t temp[MAX_PATH + 1]{}, name[MAX_PATH + 1]{};
        Require(GetTempPathW(MAX_PATH, temp) && GetTempFileNameW(temp, L"yra", 0, name), "exclusive temporary path");
        root = name;
        Require(root.is_absolute() && DeleteFileW(name) && CreateDirectoryW(name, nullptr), "create owned scratch directory");
        folder = root / L"\u63d2\u4ef6";
        Require(CreateDirectoryW(folder.c_str(), nullptr), "Unicode executable directory");
    }
    void Copy(const std::filesystem::path& source, const wchar_t* name) {
        const auto target = folder / name;
        Require(CopyFileW(source.c_str(), target.c_str(), TRUE), "copy owned test input");
        files.push_back(target);
    }
    ~Scratch() {
        for (const auto& file : files) DeleteFileW(file.c_str());
        RemoveDirectoryW(folder.c_str());
        RemoveDirectoryW(root.c_str());
    }
};
void Configure(const wchar_t* primary = L"", const wchar_t* companions = L"", const wchar_t* autoload = L"")
{
    Require(!_wputenv_s(L"YR_X64_EXTENSION", primary) && !_wputenv_s(L"YR_X64_EXTENSIONS", companions) &&
        !_wputenv_s(L"YR_X64_AUTOLOAD", autoload), "configure child environment");
}
void Run(const Scratch& scratch, int expected, bool rollback = false)
{
    const auto exe = scratch.folder / L"host.exe";
    auto command = L"\"" + exe.wstring() + L"\" --child " + std::to_wstring(expected) + (rollback ? L" 1" : L" 0");
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    Require(CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
        scratch.root.c_str(), &startup, &process), "launch real executable with a different working directory");
    CloseHandle(process.hThread);
    const auto waited = WaitForSingleObject(process.hProcess, 30000);
    if (waited != WAIT_OBJECT_0) { TerminateProcess(process.hProcess, 1); WaitForSingleObject(process.hProcess, INFINITE); }
    DWORD result = 1;
    GetExitCodeProcess(process.hProcess, &result);
    CloseHandle(process.hProcess);
    Require(waited == WAIT_OBJECT_0 && !result, "isolated autoload child");
}
}
int wmain(int argc, wchar_t** argv)
{
    if (argc == 4 && !std::wcscmp(argv[1], L"--child")) return Child(_wtoi(argv[2]), _wtoi(argv[3]) != 0);
    Require(argc == 4, "sample, short ABI and ordinary DLL paths");
    CheckImages();
    Scratch scratch;
    wchar_t self[32768]{};
    Require(GetModuleFileNameW(nullptr, self, 32768), "locate test executable");
    scratch.Copy(self, L"host.exe");
    Configure(); Run(scratch, 0);
    scratch.Copy(std::filesystem::absolute(argv[3]), L"00-runtime.dll");
    const auto malformed = scratch.folder / L"broken.dll";
    { std::ofstream stream(malformed, std::ios::binary); stream << "MZ"; Require(bool(stream), "create malformed candidate"); }
    scratch.files.push_back(malformed);
    Configure(); Run(scratch, 0);
    scratch.Copy(std::filesystem::absolute(argv[1]), L"b-extension.dll");
    scratch.Copy(std::filesystem::absolute(argv[1]), L"a-extension.DLL");
    Configure(); Run(scratch, 2);
    Configure(L"", L"", L"1"); Run(scratch, 2);
    Configure(L"", L"", L"0"); Run(scratch, 0);
    Configure(L"", L"", L"invalid"); Run(scratch, 0);
    const auto first = (scratch.folder / L"a-extension.DLL").wstring();
    const auto second = (scratch.folder / L"b-extension.dll").wstring();
    Configure(second.c_str(), L"", L"0"); Run(scratch, 1);
    Configure(L"", first.c_str(), L"invalid"); Run(scratch, 1);
    Configure((scratch.folder / L"missing.dll").c_str()); Run(scratch, 0);
    scratch.Copy(std::filesystem::absolute(argv[2]), L"z-bad-extension.dll");
    Configure(); Run(scratch, 1, true);
    scratch.Copy(std::filesystem::absolute(argv[2]), L"01-bad-primary.dll");
    Configure(); Run(scratch, 0);
    std::puts("PASS EXE-local discovery, Unicode paths, no runtime execution, overrides, disable and group rollback");
    return 0;
}
