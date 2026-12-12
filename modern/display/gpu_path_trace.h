// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>
#include <cstdio>
#include <memory>

namespace YR::Display {

// Opt-in event log. A single fprintf keeps game and paint thread events intact.
// Count commands at the operation itself, including work between presentations.
inline void Trace_Gpu_Path(const char* operation, const char* reason, std::size_t commands = 0,
    std::size_t pixels = 0, long result = 0) noexcept
{
    static const auto stream = [] {
        wchar_t path[1024]{};
        const auto size = GetEnvironmentVariableW(L"YR_X64_GPU_PATH_TRACE", path, 1024);
        FILE* file = nullptr;
        if (size && size < 1024 && !_wfopen_s(&file, path, L"wt"))
            std::fputs("operation,reason,commands,pixels,hresult\n", file);
        return std::unique_ptr<FILE, decltype(&std::fclose)>{file, &std::fclose};
    }();
    if (stream) {
        std::fprintf(stream.get(), "%s,%s,%zu,%zu,%08lx\n", operation, reason, commands, pixels,
            static_cast<unsigned long>(result));
        std::fflush(stream.get());
    }
}

} // namespace YR::Display
