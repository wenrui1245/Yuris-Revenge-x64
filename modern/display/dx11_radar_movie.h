// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "dx11_movie_layer.h"

#include <cstring>
#include <memory>

namespace YR::Display {

// A queued movie must never replace the currently playing one at Open.
// Position is relative to the sidebar until a successful copy publishes it.
struct Dx11RadarMovie {
    Dx11MovieLayer layer;
    BinkInfo* owner{};
    RECT bounds{}, tooltip{}, clip{}, cover[2]{};
    POINT shift{};
    bool visible{}, restore{}, traced{};

    bool Upload(ID3D11Device& device, ID3D11DeviceContext& context, BinkInfo* movie, POINT origin)
    {
        LegacyBink::VideoPlanes frame{};
        if (!LegacyBink::Frame_Planes(movie, frame)) return false;
        // A new decoder starts its own serial sequence at one.
        if (movie != owner) *this = {};
        if (!layer.Upload(device, context, frame, origin)) return false;
        owner = movie;
        bounds = {origin.x, origin.y, origin.x + frame.width, origin.y + frame.height};
        visible = restore = false;
        return true;
    }

    void Publish(RECT source, POINT offset) noexcept
    {
        RECT overlap{};
        if (!IntersectRect(&overlap, &bounds, &source)) return; // e.g. credits-only refresh
        shift = offset;
        clip = overlap;
        OffsetRect(&clip, shift.x, shift.y);
        cover[0] = tooltip;
        OffsetRect(&cover[0], shift.x, shift.y);
        visible = true;
    }

    void Close() noexcept
    {
        // Radar deletes the player before drawing the tooltip and publishing
        // the last sidebar patch. Only on close, preserve those three planes
        // for device replacement after FFmpeg has released the frame.
        LegacyBink::VideoPlanes frame{};
        if (LegacyBink::Frame_Planes(owner, frame)) {
            const auto bytes = [](int pitch, int width, int height) {
                return std::size_t(pitch) * (height - 1) + width;
            };
            const auto y = bytes(frame.pitch[0], frame.width, frame.height);
            const auto u = bytes(frame.pitch[1], frame.width / 2, frame.height / 2);
            const auto v = bytes(frame.pitch[2], frame.width / 2, frame.height / 2);
            tail.reset(new (std::nothrow) std::uint8_t[y + u + v]);
            if (tail) {
                saved = frame;
                saved.data[0] = static_cast<std::uint8_t*>(std::memcpy(tail.get(), frame.data[0], y));
                saved.data[1] = static_cast<std::uint8_t*>(std::memcpy(tail.get() + y, frame.data[1], u));
                saved.data[2] = static_cast<std::uint8_t*>(std::memcpy(tail.get() + y + u, frame.data[2], v));
            }
        }
        owner = nullptr;
    }

    void Release_Device() noexcept
    {
        restore = owner || tail;
        layer = {};
    }

    bool Draw(ID3D11Device& device, ID3D11DeviceContext& context, SIZE client, SIZE logical)
    {
        if (!visible) return false;
        if (restore) {
            LegacyBink::VideoPlanes frame{};
            if (owner && !LegacyBink::Frame_Planes(owner, frame)) return false;
            if (!layer.Upload(device, context, owner ? frame : saved, {bounds.left, bounds.top})) return false;
            restore = false;
        }
        return layer.Draw(context, client, logical, cover, shift, &clip);
    }

private:
    std::unique_ptr<std::uint8_t[]> tail;
    LegacyBink::VideoPlanes saved{};
};

} // namespace YR::Display
