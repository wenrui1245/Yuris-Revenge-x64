// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dxgi.h>

namespace YR::Display {

inline bool Device_Lost(HRESULT result) noexcept
{
    return result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET ||
        result == DXGI_ERROR_DEVICE_HUNG || result == DXGI_ERROR_DRIVER_INTERNAL_ERROR;
}

// Owned by the window thread. A failed Initialize has already dropped the
// swap chain. The retry must go through Initialize again, never just Resize.
struct DisplayRecovery {
    ULONGLONG retryAt = 0;
    unsigned delay = 250;
    bool rebuild = false;

    void Defer(ULONGLONG now, bool replace) noexcept
    {
        rebuild = replace;
        retryAt = now + delay;
        if (delay < 4000) delay *= 2;
    }
    bool Due(ULONGLONG now) const noexcept { return retryAt && now >= retryAt; }
    void Restored() noexcept { *this = {}; }
};

} // namespace YR::Display
