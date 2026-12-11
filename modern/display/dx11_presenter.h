// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <memory>

namespace YR::Display {

struct Rgb565FrameView {
    const void* pixels;
    std::uint32_t width;
    std::uint32_t height;
    std::size_t pitch;
};

enum class Dx11Driver {
    HardwareThenWarp,
    HardwareOnly,
    WarpOnly,
};

// All operations belong to the HWND's window thread. The caller owns the HWND
// and must release the presenter before destroying it.
class Dx11Presenter {
public:
    Dx11Presenter();
    ~Dx11Presenter();

    Dx11Presenter(const Dx11Presenter&) = delete;
    Dx11Presenter& operator=(const Dx11Presenter&) = delete;

    HRESULT Initialize(HWND window, Dx11Driver driver = Dx11Driver::HardwareThenWarp);
    // Zero client size suspends presentation and preserves the last frame.
    HRESULT Resize(std::uint32_t clientWidth, std::uint32_t clientHeight);

    // The source is native-endian RGB565, top down, and borrowed only for the call.
    HRESULT Submit(Rgb565FrameView frame);
    // S_FALSE indicates a suspended window or no uploaded frame.
    HRESULT Redraw();
    void Reset() noexcept;

private:
    struct State;
    std::unique_ptr<State> state;
};

} // namespace YR::Display
