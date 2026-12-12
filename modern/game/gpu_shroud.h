// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "display/dx11_sprite_raster.h"
#include "shroud_blit.h"
#include "raster_buffer_address.h"

#include <optional>

namespace YR::Display {

// Only an active hardware frame, after its uniform reset, can replace the live alpha ring.
bool Shroud_Frame_Ready() noexcept;
void Shroud_Reset(ABuffer& alpha, bool uniform) noexcept;
void Shroud_Flush(ABuffer& alpha) noexcept;
std::optional<Raster::ShroudMaskScope> Capture_Shroud(ABuffer* alpha, const Rect& viewport, bool eligible) noexcept;

// Callers passing deferred=true queue a draw, or resolve the same rectangle before its CPU fallback.
RasterBufferAddress Shroud_Offset(ABuffer& alpha, Point2D origin, int width, int height, bool deferred) noexcept;
void Shroud_Read(const Rect& screen) noexcept;
bool Shroud_Deferred() noexcept;

struct ShroudImage;
class Dx11ShroudMask;

// The presenting thread only touches this copy under the existing scene mutex.
// Neither the SHP assets nor the live ABuffer are borrowed by the snapshot.
class PublishedShroud final : public NativeAlphaSource {
public:
    PublishedShroud();
    ~PublishedShroud();
    bool Capture(const Rect& source, const Rect& mapped) noexcept;
    void Reset() noexcept;
    NativeAlphaSource* Source() noexcept { return image ? this : nullptr; }
    void Replay(std::span<unsigned short> alpha, unsigned width) const noexcept;
    ID3D11ShaderResourceView* Resolve(ID3D11Device& device, ID3D11DeviceContext& context,
        unsigned width, unsigned height) noexcept override;

private:
    std::shared_ptr<const ShroudImage> image;
    Point2D origin{0, 0};
    std::unique_ptr<Dx11ShroudMask> mask;
    ID3D11Device* owner = nullptr;
    unsigned maskWidth = 0;
    unsigned maskHeight = 0;
    bool rendered = false;
};

} // namespace YR::Display
