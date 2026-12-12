// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "abuffer.h"
#include "game/gpu_shroud.h"
#include "display/dx11_shroud_mask.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <new>
#include <vector>

namespace YR::Display {
namespace {
using Raster::ShroudStamp;
constexpr unsigned Frames = 47;
constexpr int Tile = 32;

// Replaying a requested tile, an aborted capture or a lost device never needs GPU readback.
// The same writer handles the live physical ring and a linear, published scene.
struct Output {
    unsigned short* base;
    unsigned size;
    unsigned first;
    unsigned pitch;

    void Draw(const ShroudStamp& stamp, const Rect& area) const noexcept
    {
        unsigned offset = first + area.Y * pitch + area.X;
        if (offset >= size) offset -= size;
        for (int y = 0; y < area.Height; ++y) {
            unsigned i = offset;
            const auto* src = stamp.pixels.empty() ? nullptr : stamp.pixels.data()
                + (stamp.source.Y + area.Y - stamp.area.Y + y) * stamp.stride
                + stamp.source.X + area.X - stamp.area.X;
            for (int x = 0; x < area.Width; ++x) {
                if (!src) base[i] = 127;
                else if (stamp.op == Raster::ShroudOp::Replace) {
                    if (src[x] != 0xfe) base[i] = src[x];
                } else if (src[x] <= 127) {
                    base[i] = static_cast<unsigned short>((std::max)(0, base[i] + src[x] - 127));
                }
                if (++i == size) i = 0;
            }
            offset += pitch;
            if (offset >= size) offset -= size;
        }
    }
};
} // namespace

struct ShroudImage {
    Rect bounds;
    std::vector<ShroudStamp> stamps;
    std::array<std::vector<unsigned char>, 2 * Frames> pixels;
};

namespace {
struct Capture final : Raster::ShroudMaskTarget {
    ABuffer* cleared = nullptr;
    ABuffer* pending = nullptr;
    Output output{};
    std::shared_ptr<ShroudImage> image, spare;
    std::bitset<2 * Frames> used;
    std::array<const unsigned char*, 2 * Frames> originals{};
    struct Cell { int first = -1, last = -1; };
    struct Link { unsigned stamp; int next; };
    std::vector<Cell> cells;
    std::vector<Link> links;
    int columns = 0;

    bool Begin(ABuffer& alpha, Rect bounds)
    {
        if (image && image.use_count() != 1) image.swap(spare);
        if (!image || image.use_count() != 1) image = std::make_shared<ShroudImage>();
        const auto address = alpha.Get_Buffer_Offset({0, 0});
        if (!address) return false;
        const auto n = static_cast<unsigned>(bounds.Width * bounds.Height);
        auto* base = reinterpret_cast<unsigned short*>(alpha.Get_Buffer_End()) - n;
        output = {base, n, static_cast<unsigned>(reinterpret_cast<unsigned short*>(address) - base),
            static_cast<unsigned>(bounds.Width)};
        image->bounds = bounds;
        image->stamps.clear();
        used.reset();
        cells.clear();
        links.clear();
        pending = &alpha;
        return true;
    }

    void Stamp(const ShroudStamp& input) noexcept override
    {
        if (pending && input.frame >= 0 && input.frame < static_cast<int>(Frames)) {
            try {
                auto stamp = input;
                if (!input.pixels.empty()) {
                    const auto slot = input.frame + (input.asset == Raster::ShroudAsset::Fog ? Frames : 0);
                    auto& pixels = image->pixels[slot];
                    if (!used[slot]) {
                        pixels.assign(input.pixels.begin(), input.pixels.end());
                        originals[slot] = input.pixels.data();
                        used.set(slot);
                    } else if (originals[slot] != input.pixels.data() || pixels.size() != input.pixels.size()) {
                        // The accelerator keys frames by asset and index. Two different sources
                        // for one slot cannot share the GPU atlas within this capture.
                        Flush();
                        output.Draw(input, input.area);
                        return;
                    }
                    stamp.pixels = pixels;
                }
                image->stamps.push_back(stamp);
                return;
            } catch (const std::bad_alloc&) {}
        }
        Flush();
        output.Draw(input, input.area);
    }

    void Clear_Rect(const Rect& area) noexcept override
    {
        Stamp({area, {0, 0}, 0, {}, Raster::ShroudAsset::Shroud, 0, Raster::ShroudOp::Replace});
    }

    template<class Visit>
    void For_Tiles(const Rect& area, Visit visit)
    {
        for (int y = area.Y / Tile; y <= (area.Y + area.Height - 1) / Tile; ++y) {
            for (int x = area.X / Tile; x <= (area.X + area.Width - 1) / Tile; ++x) {
                visit(cells[y * columns + x], x, y);
            }
        }
    }

    void Index()
    {
        // Built only on the first CPU read of a captured frame. Each intersected
        // tile gets one link per stamp in painter order, avoiding a scan per read.
        columns = (image->bounds.Width + Tile - 1) / Tile;
        cells.resize(columns * ((image->bounds.Height + Tile - 1) / Tile));
        for (unsigned i = 0; i < image->stamps.size(); ++i) {
            For_Tiles(image->stamps[i].area, [&](Cell& cell, int, int) {
                const int index = static_cast<int>(links.size());
                links.push_back({i, -1});
                if (cell.last == -1) cell.first = index;
                else links[cell.last].next = index;
                cell.last = index;
            });
        }
    }

    void Read(const Rect& area) noexcept
    {
        if (image->stamps.empty()) return;
        if (cells.empty()) {
            try {
                Index();
            } catch (const std::bad_alloc&) {
                cells.clear();
                Flush();
                return;
            }
        }
        For_Tiles(area, [&](Cell& cell, int x, int y) {
            // Consume each tile just once, including accumulated darkening.
            for (int i = cell.first; i != -1; i = links[i].next) {
                const auto& stamp = image->stamps[links[i].stamp];
                output.Draw(stamp, Intersect(stamp.area, Rect(x * Tile, y * Tile, Tile, Tile)));
            }
            cell.first = -1;
        });
    }

    void Flush() noexcept
    {
        if (!pending) return;
        if (cells.empty()) {
            for (const auto& stamp : image->stamps) output.Draw(stamp, stamp.area);
        } else {
            Read({0, 0, image->bounds.Width, image->bounds.Height});
        }
        pending = nullptr;
    }
};

thread_local Capture capture;
} // namespace

void Shroud_Reset(ABuffer& alpha, bool uniform) noexcept
{
    if (capture.pending == &alpha) capture.pending = nullptr;
    capture.cleared = uniform ? &alpha : nullptr;
}

void Shroud_Flush(ABuffer& alpha) noexcept
{
    if (capture.cleared == &alpha) capture.cleared = nullptr;
    if (capture.pending == &alpha) capture.Flush();
}

std::optional<Raster::ShroudMaskScope> Capture_Shroud(ABuffer* alpha, const Rect& viewport, bool eligible) noexcept
{
    if (!alpha || !eligible || capture.cleared != alpha || !Shroud_Frame_Ready()) return {};
    const auto& bounds = alpha->Get_Bounds();
    if (!bounds.Is_Valid() || bounds.X != 0 || bounds.Y < 0 || viewport.X || viewport.Y != bounds.Y ||
        viewport.Width != bounds.Width || viewport.Height != bounds.Height) return {};
    try {
        if (capture.Begin(*alpha, bounds)) {
            return std::optional<Raster::ShroudMaskScope>(std::in_place, *alpha, capture);
        }
    } catch (const std::bad_alloc&) {}
    return {};
}

bool Shroud_Deferred() noexcept
{
    return capture.pending != nullptr;
}

RasterBufferAddress Shroud_Offset(ABuffer& alpha, Point2D origin, int width, int height, bool deferred) noexcept
{
    if (capture.pending == &alpha) {
        const auto& bounds = capture.image->bounds;
        if (origin.X >= 0 && origin.Y >= 0 && width > 0 && height > 0 &&
            origin.X <= bounds.Width - width && origin.Y <= bounds.Height - height) {
            if (!deferred) capture.Read({origin.X, origin.Y, width, height});
            const auto& ring = capture.output;
            unsigned i = ring.first + origin.Y * ring.pitch + origin.X;
            if (i >= ring.size) i -= ring.size;
            return reinterpret_cast<RasterBufferAddress>(ring.base + i);
        }
    }
    return alpha.Get_Buffer_Offset(origin);
}

void Shroud_Read(const Rect& screen) noexcept
{
    if (!capture.pending) return;
    const auto& bounds = capture.image->bounds;
    auto area = Intersect(screen, bounds);
    if (area.Is_Valid()) {
        area.Y -= bounds.Y;
        capture.Read(area);
    }
}

PublishedShroud::PublishedShroud() = default;
PublishedShroud::~PublishedShroud() = default;

bool PublishedShroud::Capture(const Rect& source, const Rect& mapped) noexcept
{
    rendered = false;
    image.reset();
    if (!capture.pending || capture.image->stamps.empty()) return false;
    const auto& bounds = capture.image->bounds;
    if (source.X || source.Y != bounds.Y || source.Width != bounds.Width || source.Height != bounds.Height) {
        capture.Flush();
        return false;
    }
    image = capture.image;
    origin = mapped.Top_Left();
    return true;
}

void PublishedShroud::Reset() noexcept
{
    image.reset();
    mask.reset();
    owner = nullptr;
    rendered = false;
}

void PublishedShroud::Replay(std::span<unsigned short> alpha, unsigned width) const noexcept
{
    if (!image) return;
    std::fill(alpha.begin(), alpha.end(), 127);
    const Output out{alpha.data(), static_cast<unsigned>(alpha.size()), origin.Y * width + origin.X, width};
    for (const auto& stamp : image->stamps) out.Draw(stamp, stamp.area);
}

ID3D11ShaderResourceView* PublishedShroud::Resolve(ID3D11Device& device, ID3D11DeviceContext& context,
    unsigned width, unsigned height) noexcept
{
    if (!image || origin.X < 0 || origin.Y < 0 || origin.X + image->bounds.Width > width ||
        origin.Y + image->bounds.Height > height) return nullptr;
    if (!mask || owner != &device || maskWidth != width || maskHeight != height) {
        try {
            mask = std::make_unique<Dx11ShroudMask>();
        } catch (const std::bad_alloc&) { return nullptr; }
        if (FAILED(mask->Initialize(device, context, width, height))) {
            mask.reset();
            return nullptr;
        }
        owner = &device;
        maskWidth = width;
        maskHeight = height;
        rendered = false;
    } else if (rendered) {
        return mask->View();
    } else {
        mask->Fill();
    }
    // Source coordinates already include clipping. Only translate the destination
    // once per recorded stamp, to the final logical scene, independent of the CPU ring.
    for (auto stamp : image->stamps) {
        stamp.area = stamp.area + origin;
        if (stamp.pixels.empty()) mask->Clear_Rect(stamp.area);
        else mask->Stamp(stamp);
    }
    if (FAILED(mask->Apply())) {
        mask.reset();
        return nullptr;
    }
    rendered = true;
    return mask->View();
}

} // namespace YR::Display
