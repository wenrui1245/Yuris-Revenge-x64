// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "extension.h"

#include <windows.h>

namespace GameExtensions {

class Module {
public:
    using Logger = void (__cdecl *)(void* context, const char* message);

    explicit Module(Logger logger, void* log_context = nullptr);
    ~Module();
    Module(const Module&) = delete;
    Module& operator=(const Module&) = delete;

    // Returns a diagnostic on failure and nullptr on success.
    [[nodiscard]] const char* Load(const wchar_t* path);
    void Load_Configured();
    void After_Logic(uint32_t frame) const;
    void Stop();

private:
    YR_ExtensionHostV1 Host;
    YR_ExtensionApiV1 Api{};
    HMODULE Library{};
    void* State{};
};

// Dispatches to the game-owned instance on the game thread.
void After_Logic(uint32_t frame);

} // namespace GameExtensions
