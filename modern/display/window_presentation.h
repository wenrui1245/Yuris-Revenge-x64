// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "window_viewport.h"

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace WindowPresentation {

struct FrameView {
    const std::uint16_t* pixels{};
    int width{};
    int height{};
    std::size_t pitch{};
};

class Host {
public:
    // The HWND's thread attaches/detaches the callback. The frame is top-down RGB565
    // and its pixels remain valid only for the duration of a synchronous Present call.
    using Present = bool (*)(void* context, HWND window, const RECT& viewport, const FrameView& frame);

    bool Attach(HWND window, SIZE logical, Present present, void* context)
    {
        if (!window || logical.cx <= 0 || logical.cy <= 0 || !present
            || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return false;
        {
            const std::lock_guard lock(mutex_);
            if (endpoint_.window) return false;
            endpoint_ = {window, logical, present, context};
        }
        InvalidateRect(window, nullptr, FALSE);
        return true;
    }

    void Detach(HWND window)
    {
        if (!window || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return;
        const std::lock_guard lock(mutex_);
        if (endpoint_.window == window) endpoint_ = {};
    }

    bool Is_Attached(HWND window) const
    {
        return Read_Endpoint(window).window != nullptr;
    }

    void On_Size(HWND window, WPARAM reason) const
    {
        if (reason != SIZE_MINIMIZED && Is_Attached(window)) {
            InvalidateRect(window, nullptr, FALSE);
        }
    }

    bool Map_Client_Point(HWND window, POINT point, MappedPoint& result) const
    {
        const auto endpoint = Read_Endpoint(window);
        if (!endpoint.window || IsIconic(window)) return false;
        const RECT viewport = Client_Viewport(window, endpoint.logical);
        if (IsRectEmpty(&viewport)) return false;
        result = Map_Viewport_Point(viewport, endpoint.logical, point);
        return true;
    }

    // Hover targets must not snap to the nearest edge when the pointer is in a black bar.
    bool Map_Hover_Point(HWND window, POINT& point) const
    {
        POINT client = point;
        if (!ScreenToClient(window, &client)) return false;
        MappedPoint mapped{};
        if (Map_Client_Point(window, client, mapped)) {
            if (!mapped.inside) return false;
            point = mapped.logical;
        } else {
            if (Is_Attached(window)) return false;
            point = client;
        }
        return true;
    }

    bool Map_Screen_Point(HWND window, POINT& point) const
    {
        POINT client = point;
        MappedPoint mapped{};
        if (!ScreenToClient(window, &client) || !Map_Client_Point(window, client, mapped)) return false;
        point = mapped.logical;
        return true;
    }

    template<class Capture>
    bool On_Paint(HWND window, const Capture& capture)
    {
        const auto endpoint = Read_Endpoint(window);
        if (!endpoint.window || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return false;
        // Validate without an HDC. The window's application drawing is entirely in Present.
        ValidateRect(window, nullptr);
        if (painting_ || IsIconic(window)) return true;

        RECT client{};
        if (!GetClientRect(window, &client) || IsRectEmpty(&client)) return true;

        const PaintScope paint(painting_);
        const FrameView frame = capture(pixels_);
        if (!frame.pixels || frame.width <= 0 || frame.height <= 0
            || frame.pitch < static_cast<std::size_t>(frame.width) * sizeof(*frame.pixels)) return true;

        const SIZE logical{frame.width, frame.height};
        const RECT viewport = Fit_Viewport({client.right, client.bottom}, logical);
        if (endpoint.present(endpoint.context, window, viewport, frame)) {
            const std::lock_guard lock(mutex_);
            if (endpoint_.window == window) endpoint_.logical = logical;
        }
        return true;
    }

private:
    struct Endpoint {
        HWND window{};
        SIZE logical{};
        Present present{};
        void* context{};
    };

    class PaintScope {
    public:
        explicit PaintScope(bool& active) : active_(active) { active_ = true; }
        ~PaintScope() { active_ = false; }
    private:
        bool& active_;
    };

    Endpoint Read_Endpoint(HWND window) const
    {
        const std::lock_guard lock(mutex_);
        return endpoint_.window == window ? endpoint_ : Endpoint{};
    }

    static RECT Client_Viewport(HWND window, SIZE logical)
    {
        RECT client{};
        if (!GetClientRect(window, &client)) return {};
        return Fit_Viewport({client.right, client.bottom}, logical);
    }

    mutable std::mutex mutex_;
    Endpoint endpoint_;
    std::vector<std::uint16_t> pixels_;
    bool painting_{};
};

inline Host GameWindow;

} // namespace WindowPresentation
