// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "game/gpu_sprite_batch.h"

#include "display/dx11_sprite_raster.h"
#include "display/game_display.h"
#include "display/dx11_presenter.h"
#include "spotlight_brighten.h"
#include "blitblit.h"
#include "surface.h"
#include "xsurface.h"
#include "_surface.h"

#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

extern HANDLE DAT_00B78168;

namespace YR::Display {
namespace {

struct PendingSprite {
    SpriteDraw draw;
    unsigned rowIndex;
    unsigned shadeIndex;
    unsigned paletteIndex;
    SpriteRasterMode mode;
    Surface* copy = nullptr;
    int copyX = 0;
    int copyY = 0;
    bool replay = false;
};

struct SpriteTables {
    const unsigned short* source;
    unsigned offset;
    int size;
    std::vector<unsigned short> values;
};

struct Batch {
    const Surface* surface = nullptr;
    bool frameActive = false;
    bool capturing = false;
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    Microsoft::WRL::ComPtr<ID3D11Device> checkedDevice;
    bool hardware = false;
    std::vector<PendingSprite> pending;
    std::vector<SpriteRasterRow> rows;
    std::vector<unsigned> bytes;
    std::vector<unsigned> tables;
    std::vector<SpriteTables> lookups;
};

struct PublishedScene {
    Surface* surface = nullptr;
    unsigned width = 0;
    unsigned height = 0;
    bool uploaded = false;
    std::size_t foreground = 0;
    std::size_t foregroundLit = 0;
    std::vector<SpriteRasterCommand> commands;
    std::vector<SpriteRasterRow> rows;
    std::vector<unsigned> bytes;
    std::vector<unsigned> tables;
    std::vector<unsigned> pixels;
    std::vector<unsigned> alpha;
    std::vector<unsigned short> fallback;
};

// Building capture and the tactical software surfaces belong to the game thread.
thread_local Batch batch;
thread_local const SpriteLockScope* lockScope = nullptr;
thread_local const SpriteCopyScope* copyScope = nullptr;
// The window paint and mouse polling paths share this copy under the mouse mutex.
PublishedScene published;

bool Acquire_Mouse_Mutex(void*& mutex, DWORD timeout)
{
    mutex = DAT_00B78168;
    if (!mutex) return true;
    const auto wait = WaitForSingleObject(mutex, timeout);
    if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED) return true;
    mutex = nullptr;
    return false;
}

bool Overlaps(const Rect& first, const Rect& second)
{
    return first.Is_Valid() && second.Is_Valid() &&
        first.X < second.X + second.Width && second.X < first.X + first.Width &&
        first.Y < second.Y + second.Height && second.Y < first.Y + first.Height;
}

bool Contains(const Rect& outer, const Rect& inner)
{
    return outer.Is_Valid() && inner.Is_Valid() && inner.X >= outer.X && inner.Y >= outer.Y &&
        inner.Width <= outer.Width - (inner.X - outer.X) &&
        inner.Height <= outer.Height - (inner.Y - outer.Y);
}

Rect Bounds(const SpriteDraw& draw)
{
    return {draw.x, draw.y, draw.width, draw.height};
}

Rect Copy_Bounds(const PendingSprite& pending)
{
    return {pending.copyX, pending.copyY, pending.draw.width, pending.draw.height};
}

Rect Bounds_On(const PendingSprite& pending, const Surface* surface)
{
    if (surface == pending.draw.dest) return Bounds(pending.draw);
    if (surface && surface == pending.copy) return Copy_Bounds(pending);
    return {0, 0, 0, 0};
}

void Clear_Batch()
{
    batch.pending.clear();
    batch.rows.clear();
    batch.bytes.clear();
    batch.tables.clear();
    batch.lookups.clear();
}

bool Hardware_Device()
{
    if (batch.checkedDevice.Get() != batch.device) {
        batch.checkedDevice = batch.device;
        batch.hardware = false;
        Microsoft::WRL::ComPtr<IDXGIDevice> dxgi;
        Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter1;
        DXGI_ADAPTER_DESC1 description{};
        if (SUCCEEDED(batch.checkedDevice.As(&dxgi)) && SUCCEEDED(dxgi->GetAdapter(&adapter)) &&
            SUCCEEDED(adapter.As(&adapter1)) && SUCCEEDED(adapter1->GetDesc1(&description))) {
            batch.hardware = !(description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE);
        }
    }
    return batch.hardware;
}

bool Enabled(const char* name)
{
    char value[2]{};
    return GetEnvironmentVariableA(name, value, sizeof value) == 1 && value[0] == '1';
}

bool Sprites_Enabled()
{
    static const bool enabled = Enabled("YR_X64_GPU_SPRITES");
    return enabled;
}

FILE* Trace()
{
    static const auto stream = [] {
        wchar_t path[1024]{};
        const DWORD length = GetEnvironmentVariableW(L"YR_X64_GPU_SPRITE_TRACE", path, 1024);
        FILE* file = nullptr;
        if (length && length < 1024 && _wfopen_s(&file, path, L"wt") == 0) {
            std::fputs("mode,draws,pixels,cpu_us,lit,shadow,foreground,foreground_lit,spotlight\n", file);
        }
        return std::unique_ptr<FILE, decltype(&std::fclose)>{file, &std::fclose};
    }();
    return stream.get();
}

unsigned Store_Bytes(const void* pixels, unsigned size)
{
    const auto offset = batch.bytes.size();
    batch.bytes.resize(offset + (size + 3u) / 4u);
    std::memcpy(batch.bytes.data() + offset, pixels, size);
    return static_cast<unsigned>(offset * sizeof(unsigned));
}

unsigned Store_Table(const unsigned short* values, int size)
{
    for (const auto& lookup : batch.lookups) {
        if (lookup.source == values && lookup.size == size &&
            std::memcmp(lookup.values.data(), values, size * sizeof(*values)) == 0) {
            return lookup.offset;
        }
    }
    const auto offset = static_cast<unsigned>(batch.tables.size());
    batch.lookups.push_back({values, offset, size, {values, values + size}});
    batch.tables.insert(batch.tables.end(), values, values + size);
    return offset;
}

unsigned short* Depth_Row(unsigned short* start, int pitch, int row)
{
    auto address = DepthBuffer->Wrap_Overflow(reinterpret_cast<RasterBufferAddress>(start)
        + static_cast<RasterBufferAddress>(pitch) * row * sizeof(*start));
    return reinterpret_cast<unsigned short*>(address);
}

unsigned short* Alpha_Row(unsigned short* start, int pitch, int row)
{
    auto address = AlphaBuffer->Wrap_Overflow(reinterpret_cast<RasterBufferAddress>(start)
        + static_cast<RasterBufferAddress>(pitch) * row * sizeof(*start));
    return reinterpret_cast<unsigned short*>(address);
}

template<class DrawPixel>
void Decode_Row(const SpriteRasterRow& row, const unsigned char* bytes, int width, DrawPixel drawPixel)
{
    auto* source = bytes + row.rleOffset;
    const auto* end = source + row.rleSize;
    const auto* zShape = row.depthOffset == SpriteRasterRow::FlatDepth
        ? nullptr : reinterpret_cast<const signed char*>(bytes + row.depthOffset);
    int remaining = row.leadSkip;
    while (remaining > 0) {
        if (source == end) return;
        if (*source++) {
            --remaining;
        } else {
            if (source == end) return;
            remaining -= *source++;
        }
    }
    // A transparent run can overshoot the clip. The Z shape starts at the first
    // token after the skip, while color, depth and alpha advance by the overshoot.
    const int firstX = -remaining;
    for (int x = firstX; x < width && source < end;) {
        const unsigned index = *source++;
        if (!index) {
            if (source == end) break;
            x += *source++;
            continue;
        }
        drawPixel(x, index, zShape ? row.baseZ - zShape[x - firstX] : row.baseZ);
        ++x;
    }
}

void Brighten_Row(unsigned short* dest, unsigned char* bytes, const SpriteRasterRow& row, int width)
{
    Brighten_Color_565(bytes + row.rleOffset, dest, width, width * sizeof(*dest), width, 1);
}

void Replay_Spotlight(Surface& surface, const Rect& bounds, unsigned firstRow)
{
    const SpriteLockScope suppress(&surface);
    auto* pixels = static_cast<unsigned short*>(surface.Lock(bounds.Top_Left()));
    if (!pixels) return;

    auto* bytes = reinterpret_cast<unsigned char*>(batch.bytes.data());
    const int pitch = surface.Stride() / sizeof(*pixels);
    for (int y = 0; y < bounds.Height; ++y) {
        Brighten_Row(pixels + y * pitch, bytes, batch.rows[firstRow + y], bounds.Width);
    }
    surface.Unlock();
}

void Replay(const PendingSprite& pending)
{
    const auto& draw = pending.draw;
    auto* copy = pending.copy;
    if (pending.mode == SpriteRasterMode::Spotlight) {
        Replay_Spotlight(*draw.dest, Bounds(draw), pending.rowIndex);
        if (copy) Replay_Spotlight(*copy, Copy_Bounds(pending), pending.rowIndex);
        return;
    }

    int stride = 0;
    unsigned short* copyPixels = nullptr;
    const SpriteLockScope suppress(copy);
    if (copy) {
        copyPixels = static_cast<unsigned short*>(copy->Lock({pending.copyX, pending.copyY}));
        stride = copy->Stride() / 2;
    }
    const auto* bytes = reinterpret_cast<const unsigned char*>(batch.bytes.data());
    for (int y = 0; y < draw.height; ++y) {
        auto* dest = draw.destPixels + (draw.pitch / 2) * y;
        auto* depth = Depth_Row(draw.depth, draw.depthStride, y);
        auto* alpha = Alpha_Row(draw.alpha, draw.alphaStride, y);
        Decode_Row(batch.rows[pending.rowIndex + y], bytes, draw.width, [&](int x, unsigned index, int incoming) {
            auto* z = Blit_Wrap_Z_Buffer(depth + x);
            if (incoming >= *z) return;
            unsigned color;
            if (draw.darken) {
                color = (dest[x] >> 1) & draw.darkenMask;
            } else {
                const unsigned a = *Blit_Wrap_A_Buffer(alpha + x);
                const unsigned shade = batch.tables[pending.shadeIndex + a];
                color = batch.tables[pending.paletteIndex + (shade | index)] | draw.tint;
            }
            dest[x] = static_cast<unsigned short>(color);
            if (copyPixels) copyPixels[stride * y + x] = dest[x];
            if (draw.depthWrite) *z = static_cast<unsigned short>(incoming);
        });
    }
    if (copyPixels) copy->Unlock();
}

void Replay_Selected()
{
    // An overlapping software draw needs every earlier sprite that can alter its Z or color.
    for (std::size_t i = batch.pending.size(); i-- > 0;) {
        auto& pending = batch.pending[i];
        if (!pending.replay) continue;
        const Rect area = Bounds(pending.draw);
        for (std::size_t earlier = 0; earlier < i; ++earlier) {
            auto& dependency = batch.pending[earlier];
            // Depth-tested draws share the tactical Z ring. All draws can also
            // affect the foreground color at their copied position.
            const bool sharesDepth = pending.mode != SpriteRasterMode::Spotlight
                && dependency.mode != SpriteRasterMode::Spotlight;
            if ((sharesDepth && Overlaps(area, Bounds(dependency.draw))) ||
                Overlaps(area, Bounds_On(dependency, pending.draw.dest)) ||
                (pending.copy && Overlaps(Copy_Bounds(pending), Bounds_On(dependency, pending.copy)))) {
                dependency.replay = true;
            }
        }
    }
    for (const auto& pending : batch.pending) {
        if (pending.replay) Replay(pending);
    }
    std::erase_if(batch.pending, [](const PendingSprite& pending) { return pending.replay; });
}

Rect Presented_Bounds(const SpriteRasterCommand& command)
{
    return {command.x, command.y, command.width, command.height};
}

void Replay_Published(unsigned short* pixels, int pitch)
{
    auto* bytes = reinterpret_cast<unsigned char*>(published.bytes.data());
    for (const auto& command : published.commands) {
        for (int y = 0; y < command.height; ++y) {
            const auto row = static_cast<std::size_t>(command.y + y);
            const auto offset = row * published.width + command.x;
            auto* dest = pixels + row * pitch + command.x;
            const auto& data = published.rows[command.firstRow + y];
            if (command.mode == SpriteRasterMode::Spotlight) {
                Brighten_Row(dest, bytes, data, command.width);
                continue;
            }
            Decode_Row(data, bytes, command.width, [&](int x, unsigned index, int z) {
                auto& packed = published.pixels[offset + x];
                if (z >= static_cast<int>(packed >> 16)) return;
                if (command.mode == SpriteRasterMode::Shadow) {
                    dest[x] = static_cast<unsigned short>((dest[x] >> 1) & command.tint);
                } else {
                    const unsigned shade = published.tables[command.shadeOffset + published.alpha[offset + x]];
                    dest[x] = static_cast<unsigned short>(published.tables[command.paletteOffset + (shade | index)] | command.tint);
                }
                if (command.depthWrite) packed = static_cast<unsigned>(z) << 16;
            });
        }
    }
}

void Materialize_Published(const Surface* surface, const Rect* region)
{
    if (surface != published.surface || published.commands.empty()) return;
    if (region && std::none_of(published.commands.begin(), published.commands.end(), [&](const auto& command) {
            return Overlaps(Presented_Bounds(command), *region);
        })) return;

    const SpriteLockScope suppress(surface);
    if (auto* pixels = static_cast<unsigned short*>(surface->Lock())) {
        Replay_Published(pixels, surface->Stride() / 2);
        surface->Unlock();
        published.commands.clear();
    }
}

void Materialize(const Surface* surface, const Rect* region)
{
    if (!surface || !Sprites_Enabled()) return;
    if (surface == VisibleSurface) {
        const SpritePresentScope guard(surface);
        if (guard) Materialize_Published(surface, region);
    }
    bool replay = false;
    for (auto& pending : batch.pending) {
        const Rect area = Bounds_On(pending, surface);
        if (area.Is_Valid() && (!region || Overlaps(*region, area))) {
            pending.replay = true;
            replay = true;
        }
    }
    if (replay) Replay_Selected();
}

void Publish(Surface* dest, const Rect& destRect, const Surface* source, const Rect& sourceRect)
{
    published.commands.clear();
    published.foreground = 0;
    published.foregroundLit = 0;
    if (std::none_of(batch.pending.begin(), batch.pending.end(), [&](const auto& pending) {
            return Contains(sourceRect, Bounds_On(pending, source));
        })) return;

    const auto width = static_cast<unsigned>(dest->Get_Width());
    const auto height = static_cast<unsigned>(dest->Get_Height());
    published.surface = dest;
    published.width = width;
    published.height = height;
    published.uploaded = false;
    const auto area = static_cast<std::size_t>(width) * height;
    published.pixels.assign(area, 0xffff0000u);
    published.alpha.assign(area, 127);
    published.fallback.resize(area);

    // Upload the entire visible tactical region, including the software layers
    // underneath the deferred building commands. UI-only pixels use neutral Z/A.
    const auto& zBounds = DepthBuffer->Get_Bounds();
    const auto& aBounds = AlphaBuffer->Get_Bounds();
    const Rect planes = Intersect(Intersect(sourceRect,
        Rect(0, zBounds.Y, zBounds.Width, zBounds.Height)),
        Rect(0, aBounds.Y, aBounds.Width, aBounds.Height));
    if (planes.Is_Valid()) {
        const int left = planes.X + destRect.X - sourceRect.X;
        const int top = planes.Y + destRect.Y - sourceRect.Y;
        const auto firstZ = DepthBuffer->Get_Buffer_Offset({planes.X, planes.Y - zBounds.Y});
        const auto firstA = AlphaBuffer->Get_Buffer_Offset({planes.X, planes.Y - aBounds.Y});
        if (firstZ && firstA) {
            for (int y = 0; y < planes.Height; ++y) {
                auto* depth = Depth_Row(reinterpret_cast<unsigned short*>(firstZ), zBounds.Width, y);
                auto* alpha = Alpha_Row(reinterpret_cast<unsigned short*>(firstA), aBounds.Width, y);
                const auto start = static_cast<std::size_t>(top + y) * width + left;
                for (int x = 0; x < planes.Width; ++x) {
                    published.pixels[start + x] = static_cast<unsigned>(*Blit_Wrap_Z_Buffer(depth + x)) << 16;
                    published.alpha[start + x] = *Blit_Wrap_A_Buffer(alpha + x);
                }
            }
        }
    }

    published.rows = batch.rows;
    published.bytes = batch.bytes;
    published.tables = batch.tables;
    for (const auto& pending : batch.pending) {
        const Rect bounds = Bounds_On(pending, source);
        if (!Contains(sourceRect, bounds)) continue;
        const auto& draw = pending.draw;
        const int left = bounds.X + destRect.X - sourceRect.X;
        const int top = bounds.Y + destRect.Y - sourceRect.Y;
        published.commands.push_back({left, top, draw.width, draw.height,
            pending.rowIndex, pending.shadeIndex, pending.paletteIndex, draw.baseZ,
            draw.darken ? draw.darkenMask : draw.tint, pending.mode, draw.depthWrite ? 1u : 0u});
        if (source == draw.dest) {
            ++published.foreground;
            if (pending.mode == SpriteRasterMode::Lit) ++published.foregroundLit;
        }
        if (pending.mode == SpriteRasterMode::Spotlight) continue;
        for (int y = 0; y < draw.height; ++y) {
            auto* depth = Depth_Row(draw.depth, draw.depthStride, y);
            auto* alpha = Alpha_Row(draw.alpha, draw.alphaStride, y);
            const auto start = static_cast<std::size_t>(top + y) * width + left;
            for (int x = 0; x < draw.width; ++x) {
                published.pixels[start + x] = static_cast<unsigned>(*Blit_Wrap_Z_Buffer(depth + x)) << 16;
                published.alpha[start + x] = *Blit_Wrap_A_Buffer(alpha + x);
            }
        }
    }
}

} // namespace

SpriteFrameScope::SpriteFrameScope(bool eligible)
{
    if (!Sprites_Enabled() || batch.frameActive) return;
    if (!eligible || !Get_Game_D3D11_Device(batch.device, batch.context) ||
        batch.device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0 || !Hardware_Device() ||
        !Acquire_Mouse_Mutex(mutex, 100)) {
        Flush_Sprite_Batch();
        Clear_Batch();
        return;
    }
    // A full tactical rebuild replaces both software copies of last frame.
    Clear_Batch();
    batch.frameActive = true;
    active = true;
}

SpriteFrameScope::~SpriteFrameScope()
{
    if (!active) return;
    batch.frameActive = false;
    if (mutex) ReleaseMutex(mutex);
}

SpriteLockScope::SpriteLockScope(const Surface* first, const Surface* second)
    : parent(lockScope), first(first), second(second)
{
    lockScope = this;
}

SpriteLockScope::~SpriteLockScope()
{
    lockScope = parent;
}

bool SpriteLockScope::Covers(const Surface* surface) const
{
    return first == surface || second == surface || (parent && parent->Covers(surface));
}

SpriteAccessScope::SpriteAccessScope(Surface* dest, const Rect& destRect,
    const Surface* source, const Rect* sourceRect)
    : locks(dest, source)
{
    if (copyScope && copyScope->tracksCopies &&
        dest == copyScope->dest && source == copyScope->source) return;
    if (source) Materialize(source, sourceRect);
    Materialize(dest, &destRect);
}

SpriteCopyScope::SpriteCopyScope(Surface* dest, const Rect& destRect,
    const Surface* source, const Rect& sourceRect)
    : locks(dest, source), dest(dest), source(source), destRect(destRect), sourceRect(sourceRect),
      tracksCopies(batch.frameActive && dest != source &&
          destRect.Width == sourceRect.Width && destRect.Height == sourceRect.Height &&
          Contains(dest->Get_Rect(), destRect) && Contains(source->Get_Rect(), sourceRect)),
      parent(copyScope)
{
    copyScope = this;
    // An entire replacement can discard the preceding GPU overlay on success.
    // A partial replacement must preserve its other pixels in the software surface.
    if (tracksCopies && dest == VisibleSurface) {
        if (!std::ranges::all_of(published.commands, [&](const auto& command) {
                return Contains(destRect, Presented_Bounds(command));
            })) {
            Materialize(dest, nullptr);
        }
    } else {
        Materialize(dest, &destRect);
    }
    if (!tracksCopies) {
        Materialize(source, &sourceRect);
        return;
    }
    for (auto& pending : batch.pending) {
        const Rect area = Bounds_On(pending, source);
        if (Overlaps(area, sourceRect) && !Contains(sourceRect, area)) pending.replay = true;
    }
    Replay_Selected();
}

SpriteCopyScope::~SpriteCopyScope()
{
    copyScope = parent;
}

void SpriteCopyScope::Commit()
{
    if (!tracksCopies) return;
    if (dest == VisibleSurface) {
        try {
            Publish(dest, destRect, source, sourceRect);
            return;
        } catch (const std::bad_alloc&) {
            published.commands.clear();
        }
        // The copy already completed with the base pixels. Restore the missing
        // sprite pixels from the now-complete source before presenting it.
        Flush_Sprite_Batch();
        dest->Blit_From(destRect, *source, sourceRect);
        return;
    }
    for (auto& pending : batch.pending) {
        if (pending.draw.dest != source || !Contains(sourceRect, Bounds(pending.draw))) continue;
        pending.copy = dest;
        pending.copyX = pending.draw.x + destRect.X - sourceRect.X;
        pending.copyY = pending.draw.y + destRect.Y - sourceRect.Y;
    }
}

SpritePresentScope::SpritePresentScope(const Surface* surface)
{
    if (surface && Sprites_Enabled()) acquired = Acquire_Mouse_Mutex(mutex, 100);
}

SpritePresentScope::~SpritePresentScope()
{
    if (mutex) ReleaseMutex(mutex);
}

bool Try_Present_Sprites(Dx11Presenter& presenter, Rgb565FrameView& frame, long& result)
{
    if (published.commands.empty() || published.surface != VisibleSurface ||
        frame.width != published.width || frame.height != published.height) {
        published.uploaded = false;
        return false;
    }

    LARGE_INTEGER start{}, end{}, frequency{};
    FILE* file = Trace();
    if (file) QueryPerformanceCounter(&start);
    const auto count = published.commands.size();
    const auto area = published.pixels.size();
    bool changed = !published.uploaded || !presenter.Retains_Sprite_Scene();
    for (unsigned y = 0; y < frame.height; ++y) {
        const auto* source = reinterpret_cast<const unsigned short*>(
            static_cast<const char*>(frame.pixels) + y * frame.pitch);
        auto* row = published.pixels.data() + static_cast<std::size_t>(y) * frame.width;
        for (unsigned x = 0; x < frame.width; ++x) {
            changed |= static_cast<unsigned short>(row[x]) != source[x];
            row[x] = (row[x] & 0xffff0000u) | source[x];
        }
    }
    const SpriteRasterInput input{published.width, published.height, published.pixels, published.alpha,
        published.commands, published.rows, published.bytes, published.tables};
    result = changed ? presenter.Submit_Sprite_Scene(input) : presenter.Redraw();
    published.uploaded = SUCCEEDED(result);
    if (file) {
        QueryPerformanceCounter(&end);
        QueryPerformanceFrequency(&frequency);
        const double elapsed = 1000000.0 * (end.QuadPart - start.QuadPart) / frequency.QuadPart;
        const auto lit = static_cast<std::size_t>(std::count_if(published.commands.begin(),
            published.commands.end(), [](const auto& command) { return command.mode == SpriteRasterMode::Lit; }));
        const auto spotlight = static_cast<std::size_t>(std::count_if(published.commands.begin(),
            published.commands.end(), [](const auto& command) { return command.mode == SpriteRasterMode::Spotlight; }));
        const char* mode = FAILED(result) ? "cpu" : changed ? "gpu" : "gpu_reuse";
        std::fprintf(file, "%s,%zu,%zu,%.3f,%zu,%zu,%zu,%zu,%zu\n", mode, count, area, elapsed,
            lit, count - lit - spotlight, published.foreground, published.foregroundLit, spotlight);
        std::fflush(file);
    }
    if (SUCCEEDED(result)) return true;

    // The copied paint buffer and the legacy visible surface must both
    // retain the scene if device recovery falls back to normal Upload.
    auto* surface = published.surface;
    const SpriteLockScope suppress(surface);
    if (auto* pixels = static_cast<unsigned short*>(surface->Lock())) {
        Replay_Published(pixels, surface->Stride() / 2);
        for (unsigned y = 0; y < frame.height; ++y) {
            std::copy_n(pixels + y * (surface->Stride() / 2), frame.width,
                published.fallback.data() + static_cast<std::size_t>(y) * frame.width);
        }
        surface->Unlock();
        frame.pixels = published.fallback.data();
        frame.pitch = static_cast<std::size_t>(frame.width) * sizeof(*pixels);
        published.commands.clear();
        return result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET;
    }
    return true;
}

void Forget_Sprite_Surface(const Surface* surface)
{
    if (!Sprites_Enabled()) return;
    const SpritePresentScope guard(surface);
    if (guard && published.surface == surface) {
        published.surface = nullptr;
        published.commands.clear();
    }
    std::erase_if(batch.pending, [&](const PendingSprite& pending) { return pending.draw.dest == surface; });
    for (auto& pending : batch.pending) {
        if (pending.copy == surface) pending.copy = nullptr;
    }
}

SpriteBatchScope::SpriteBatchScope(Surface* target)
{
    if (!batch.frameActive || !target || batch.surface || !DepthBuffer || !AlphaBuffer) return;
    batch.surface = target;
    owner = true;
}

SpriteBatchScope::~SpriteBatchScope()
{
    if (owner) batch.surface = nullptr;
}

SpriteCaptureGuard::SpriteCaptureGuard(Surface& target, bool eligible)
{
    capturing = eligible && batch.surface == &target && !batch.capturing;
    if (capturing) batch.capturing = true;
}

SpriteCaptureGuard::~SpriteCaptureGuard()
{
    if (capturing) batch.capturing = false;
}

void Flush_Before_Surface_Access(const Surface* surface)
{
    if (batch.capturing && surface == batch.surface) return;
    if (!lockScope || !lockScope->Covers(surface)) Materialize(surface, nullptr);
}

bool Is_Sprite_Capture_Active(const Surface* surface)
{
    return batch.surface && batch.surface == surface && !batch.capturing;
}

bool Try_Queue_Sprite(const SpriteDraw& draw)
{
    if (!batch.capturing || draw.dest != batch.surface || !draw.destPixels || !draw.encoded ||
        !draw.alpha || !draw.depth || (!draw.darken && (!draw.shadeTable || !draw.palette || draw.paletteSize < 256)) ||
        draw.width <= 0 || draw.height <= 0 || draw.x < 0 || draw.y < 0 || draw.leadSkip < 0 ||
        (draw.zShape && draw.width > draw.zStride) ||
        draw.width > draw.dest->Get_Width() - draw.x || draw.height > draw.dest->Get_Height() - draw.y ||
        draw.pitch < 2 * draw.dest->Get_Width()) return false;

    const auto firstSprite = std::ranges::find_if(batch.pending,
        [](const auto& pending) { return pending.mode != SpriteRasterMode::Spotlight; });
    if (firstSprite != batch.pending.end()) {
        const auto& first = firstSprite->draw;
        if (first.depthStride != draw.depthStride || first.alphaStride != draw.alphaStride) return false;
    }
    if (!draw.darken) {
        for (int y = 0; y < draw.height; ++y) {
            auto* alpha = Alpha_Row(draw.alpha, draw.alphaStride, y);
            for (int x = 0; x < draw.width; ++x) {
                if (*Blit_Wrap_A_Buffer(alpha + x) >= 256) return false;
            }
        }
    }
    const auto rowIndex = static_cast<unsigned>(batch.rows.size());
    const auto rewind = batch.bytes.size();
    const auto tablesBefore = batch.tables.size();
    const auto lookupsBefore = batch.lookups.size();
    try {
        auto* source = draw.encoded;
        int baseZ = draw.baseZ;
        int zFraction = draw.zFraction;
        for (int row = 0; row < draw.height; ++row) {
            const unsigned length = source[0] | (static_cast<unsigned>(source[1]) << 8);
            if (length < 3) {
                batch.rows.resize(rowIndex);
                batch.bytes.resize(rewind);
                return false;
            }
            const auto encodedOffset = Store_Bytes(source + 2, length - 2);
            const auto depthOffset = draw.zShape ? Store_Bytes(draw.zShape + row * draw.zStride, draw.width)
                                                : SpriteRasterRow::FlatDepth;
            batch.rows.push_back({encodedOffset, length - 2, depthOffset, baseZ, draw.leadSkip});
            source += length;
            if (!draw.zShape) {
                zFraction += draw.zStepDenominator;
                if (zFraction >= draw.zStepNumerator) {
                    baseZ += draw.zWrapIncrement;
                    zFraction -= draw.zStepNumerator;
                }
            }
        }
        unsigned shade = 0;
        unsigned palette = 0;
        if (!draw.darken) {
            shade = Store_Table(draw.shadeTable, 256);
            palette = Store_Table(draw.palette, draw.paletteSize);
        }
        const auto mode = draw.darken ? SpriteRasterMode::Shadow : SpriteRasterMode::Lit;
        batch.pending.push_back({draw, rowIndex, shade, palette, mode});
        return true;
    } catch (const std::bad_alloc&) {
        batch.rows.resize(rowIndex);
        batch.bytes.resize(rewind);
        batch.tables.resize(tablesBefore);
        batch.lookups.resize(lookupsBefore);
        return false;
    }
}

bool Try_Queue_Spotlight(Surface& dest, const Rect& destClip, Rect destRect,
    const Surface& mask, const Rect& maskClip, Rect maskRect)
{
    if (!batch.frameActive || batch.capturing || (&dest != CompositeSurface && &dest != TileSurface)
        || !DepthBuffer || !AlphaBuffer || dest.Bytes_Per_Pixel() != 2 || mask.Bytes_Per_Pixel() != 1
        || mask.Stride() < mask.Get_Width()) return false;

    if (!XSurface::Clip_Software_Copy(destRect, destClip, dest.Get_Rect(), maskRect, maskClip, mask.Get_Rect())) {
        return true;
    }
    const auto destPoint = destClip.Top_Left() + destRect.Top_Left();
    if (!dest.Can_Lock(destPoint.X, destPoint.Y)) return false;

    const auto* pixels = static_cast<const unsigned char*>(mask.Lock(maskClip.Top_Left() + maskRect.Top_Left()));
    if (!pixels) return false;

    const int pitch = mask.Stride();
    const auto firstRow = static_cast<unsigned>(batch.rows.size());
    const auto rewind = batch.bytes.size();
    const auto width = static_cast<unsigned>(destRect.Width);
    SpriteDraw draw{};
    draw.dest = &dest;
    draw.x = destPoint.X;
    draw.y = destPoint.Y;
    draw.width = destRect.Width;
    draw.height = destRect.Height;
    try {
        for (int y = 0; y < draw.height; ++y) {
            const auto offset = Store_Bytes(pixels + y * pitch, width);
            batch.rows.push_back({offset, width, SpriteRasterRow::FlatDepth});
        }
        batch.pending.push_back({draw, firstRow, 0, 0, SpriteRasterMode::Spotlight});
    } catch (const std::bad_alloc&) {
        batch.rows.resize(firstRow);
        batch.bytes.resize(rewind);
        mask.Unlock();
        return false;
    }
    mask.Unlock();
    return true;
}

void Flush_Sprite_Batch()
{
    for (auto& pending : batch.pending) Replay(pending);
    batch.pending.clear();
}

} // namespace YR::Display
