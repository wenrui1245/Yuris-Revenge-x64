// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>

namespace YR::Display {

enum class MenuPlane : unsigned { Control, Drop, Tooltip };

// One ordered list per WM_PAINT. Rectangles are half-open in logical pixels.
// Keep FNT rows packed, including any padding. No font or surface pointers
// survive the synchronous upload, including when a dialog replaces its font.
struct MenuPaint {
    struct Quad {
        RECT rect;
        unsigned mode, offset, pitch, first;
        unsigned color, width, height, key;
    };
    static_assert(sizeof(Quad) == 48);
    static constexpr unsigned MaxQuads = 4096, MaxBytes = 2 * 1024 * 1024;
    std::vector<Quad> quads;
    std::vector<std::uint8_t> bytes;
    bool failed = false;

    void Reset() noexcept
    {
        quads.clear();
        bytes.clear();
        failed = false;
    }

    void Fill(RECT rect, unsigned color)
    {
        if (!IsRectEmpty(&rect)) Append({rect, 0, 0, 0, 0, color & 65535u});
    }

    void Glyph(RECT rect, const void* data, int pitch, int first, unsigned color)
    {
        if (IsRectEmpty(&rect)) return;
        const unsigned height = rect.bottom - rect.top;
        if (!data || pitch < 1 || pitch > 256 || first < 0 || rect.right - rect.left > pitch * 8 - first
            || height > 256) {
            failed = true;
            return;
        }
        const auto offset = Copy(data, pitch * height);
        Append({rect, 1, offset, unsigned(pitch), unsigned(first), color & 65535u});
    }

    unsigned Copy(const void* data, unsigned size)
    {
        const auto offset = unsigned(bytes.size());
        if (failed || size > MaxBytes - offset) {
            failed = true;
            return 0;
        }
        bytes.resize(offset + size);
        std::memcpy(bytes.data() + offset, data, size);
        return offset;
    }

    void Append(Quad quad)
    {
        if (quads.size() == MaxQuads) failed = true;
        if (!failed) quads.push_back(quad);
    }
};

// The window thread can reenter owner draw. A nested paint temporarily
// suspends the recorder, so it cannot append to its parent's draw list.
struct MenuCapture {
    static inline thread_local MenuCapture* current{};
    MenuPaint& paint;
    const void* surface;
    const void* font{};
    MenuCapture* previous;

    MenuCapture(MenuPaint& list, const void* target)
        : paint(list), surface(target), previous(current) { current = this; }
    ~MenuCapture() { current = previous; }
};

inline constexpr unsigned MenuPaintDrawn = 1u << 12;
bool Set_Menu_Paint(HWND dialog, HWND window, const MenuPaint& paint, MenuPlane plane);

} // namespace YR::Display
