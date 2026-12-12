// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "dx11_movie_layer.h"
#include "game_movie.h"

#include <cstring>
#include <memory>

namespace YR::Display {

// A queued movie must never replace the currently playing one at Open.
// Position is relative to the sidebar until a successful copy publishes it.
struct Dx11RadarMovie {
    Dx11MovieLayer layer;
    BinkInfo* owner{};
    VQHandle* vqa{};
    RECT bounds{}, tooltip{}, clip{}, cover[2]{};
    POINT shift{};
    bool visible{}, restore{}, traced{};
    std::uint64_t serial{};

    bool Upload(ID3D11Device& device, ID3D11DeviceContext& context, BinkInfo* movie, POINT origin)
    {
        LegacyBink::VideoPlanes frame{};
        if (!LegacyBink::Frame_Planes(movie, frame)) return false;
        // A new decoder starts its own serial sequence at one.
        if (movie != owner) *this = {};
        if (!layer.Upload(device, context, frame, origin)) return false;
        // Focus redraw can submit the same paused frame without a new
        // sidebar copy. Its published position and tooltip remain valid.
        visible = visible && serial == frame.serial && bounds.left == origin.x && bounds.top == origin.y;
        serial = frame.serial;
        owner = movie;
        bounds = {origin.x, origin.y, origin.x + frame.width,
            origin.y + (std::min)(frame.height, RadarMovieHeight)};
        restore = false;
        return true;
    }

    bool Upload_Vqa(ID3D11Device& device, ID3D11DeviceContext& context,
        VQHandle* movie, const VqaPlane& frame, POINT origin)
    {
        if (vqa != movie) *this = {};
        if (!layer.Upload_Vqa(device, context, frame, origin, {frame.width, frame.height})) return false;
        vqa = movie;
        bounds = {origin.x, origin.y, origin.x + frame.width,
            origin.y + (std::min)(frame.height, RadarMovieHeight)};
        visible = restore = false;
        return true;
    }

    void Publish(RECT source, POINT offset) noexcept
    {
        RECT overlap{};
        if (!IntersectRect(&overlap, &bounds, &source)) return; // e.g. credits-only refresh
        OffsetRect(&overlap, offset.x, offset.y);
        if (!visible || shift.x != offset.x || shift.y != offset.y ||
            overlap.left < clip.left || overlap.top < clip.top ||
            overlap.right > clip.right || overlap.bottom > clip.bottom) clip = overlap;
        shift = offset;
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
        } else {
            VqaPlane rgb{};
            if (Get_Radar_Bink_Pixels(owner, rgb)) Save_Pixels(rgb);
        }
        owner = nullptr;
    }

    void Close_Vqa() noexcept
    {
        VqaPlane frame{};
        if (Get_Radar_Vqa_Plane(vqa, frame)) Save_Pixels(frame);
        vqa = nullptr;
    }

    void Release_Device() noexcept
    {
        restore = owner || vqa || tail;
        layer = {};
    }

    bool Restore(ID3D11Device& device, ID3D11DeviceContext& context)
    {
        const POINT origin{bounds.left, bounds.top};
        VqaPlane plane = savedVqa;
        if (vqa) {
            if (!Get_Radar_Vqa_Plane(vqa, plane)) return false;
        } else if (!plane.pixels) {
            LegacyBink::VideoPlanes frame = saved;
            if ((!owner || LegacyBink::Frame_Planes(owner, frame))
                && layer.Upload(device, context, frame, origin)) {
                restore = false;
                return true;
            }
            // Keep the paused frame even when swscale is the only matching
            // conversion path on recovery. The sidebar and tooltip stay intact.
            if (!Get_Radar_Bink_Pixels(owner, plane)) return false;
        }
        if (!layer.Upload_Vqa(device, context, plane, origin, {plane.width, plane.height})) return false;
        restore = false;
        return true;
    }

    bool Draw(ID3D11DeviceContext& context, SIZE client, SIZE logical)
    {
        if (!visible || restore) return false;
        RECT extra[2]{};
        cover[1] = {};
        Radar_Dialog_Cover(cover[1], extra[0], extra[1]);
        return layer.Draw(context, client, logical, cover, shift, &clip,
            extra[0].right || extra[1].right ? &extra : nullptr);
    }

private:
    void Save_Pixels(const VqaPlane& frame) noexcept
    {
        // Save only the native image and any indexed palette on close.
        const bool indexed = frame.format == VqaPlane::Format::Indexed;
        const auto bytes = std::size_t(frame.pitch) * (frame.height - 1) + frame.width * (indexed ? 1 : 2);
        tail.reset(new (std::nothrow) std::uint8_t[bytes + (indexed ? 768 : 0)]);
        if (tail) {
            savedVqa = frame;
            savedVqa.pixels = static_cast<std::uint8_t*>(std::memcpy(tail.get(), frame.pixels, bytes));
            savedVqa.palette = indexed ? static_cast<std::uint8_t*>(
                std::memcpy(tail.get() + bytes, frame.palette, 768)) : nullptr;
        }
    }

    std::unique_ptr<std::uint8_t[]> tail;
    LegacyBink::VideoPlanes saved{};
    VqaPlane savedVqa{};
};

} // namespace YR::Display
