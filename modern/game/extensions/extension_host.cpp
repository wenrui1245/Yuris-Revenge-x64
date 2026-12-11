// SPDX-License-Identifier: GPL-3.0-or-later
#include "extension_host.h"

#include <cstdlib>
#include <memory>

namespace GameExtensions {
namespace {

bool Is_Local_Path(const wchar_t* path)
{
    if (!path || !((path[0] >= L'A' && path[0] <= L'Z') ||
        (path[0] >= L'a' && path[0] <= L'z')) || path[1] != L':' ||
        (path[2] != L'\\' && path[2] != L'/')) {
        return false;
    }
    const wchar_t drive[] = {path[0], L':', L'\\', L'\0'};
    return GetDriveTypeW(drive) != DRIVE_REMOTE;
}

} // namespace

Module::Module(Logger logger, void* log_context)
    : Host{sizeof(Host), YR_EXTENSION_ABI_V1, log_context, logger}
{
}

Module::~Module()
{
    Stop();
}

const char* Module::Load(const wchar_t* path)
{
    if (Library) return "Native extension is already loaded";
    if (!Is_Local_Path(path)) return "Native extension requires an absolute local DLL path";

    const auto library = LoadLibraryExW(path, nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!library) return "Could not load the native extension DLL";

    const auto query = reinterpret_cast<YR_ExtensionQuery>(GetProcAddress(library, YR_EXTENSION_QUERY_EXPORT));
    const auto* api = query ? query(Host.abi_version) : nullptr;
    if (!api || api->struct_size < sizeof(Api) || api->abi_version != Host.abi_version ||
        !api->start || !api->stop) {
        FreeLibrary(library);
        return "Native extension ABI is incompatible";
    }
    void* state = nullptr;
    if (api->start(&Host, &state) != 0) {
        FreeLibrary(library);
        return "Native extension initialization failed";
    }

    Api = *api;
    Library = library;
    State = state;
    return nullptr;
}

void Module::Load_Configured()
{
    wchar_t* setting = nullptr;
    size_t length = 0;
    const auto result = _wdupenv_s(&setting, &length, L"YR_X64_EXTENSION");
    const std::unique_ptr<wchar_t, decltype(&std::free)> path(setting, &std::free);
    const char* message = nullptr;
    if (result != 0) {
        message = "Could not read YR_X64_EXTENSION";
    } else if (path && *path.get()) {
        const char* error = Load(path.get());
        message = error ? error : "Native extension loaded";
    }
    if (message && Host.log) Host.log(Host.log_context, message);
}

void Module::After_Logic(uint32_t frame) const
{
    if (Library && Api.after_logic) Api.after_logic(State, frame);
}

void Module::Stop()
{
    if (!Library) return;
    const auto library = Library;
    Library = nullptr;
    Api.stop(State);
    State = nullptr;
    Api = {};
    FreeLibrary(library);
}

} // namespace GameExtensions
