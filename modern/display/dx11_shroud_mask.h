// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../shroud_blit.h"

#include <d3d11.h>

#include <memory>

namespace YR::Display {

class Dx11ShroudMask final : public Raster::ShroudMaskTarget {
public:
    Dx11ShroudMask();
    ~Dx11ShroudMask();

    // Use on the immediate context's thread. Reinitialize on device, alpha ring or
    // tactical scene replacement. The ring starts with a uniform value.
    HRESULT Initialize(ID3D11Device& device, ID3D11DeviceContext& context, int width,
        int height, unsigned short value = 127, unsigned ringOffset = 0);
    void Pan(int x, int y, unsigned short value = 127) noexcept;
    void Fill(unsigned short value = 127) noexcept;

    // Move the overlap of an already resolved linear scene. Exposed strips
    // are cleared by the same recorded rectangles as the live CPU ring.
    HRESULT Move(const Rect& source, Point2D dest) noexcept;

    void Stamp(const Raster::ShroudStamp& stamp) noexcept override;
    void Clear_Rect(const Rect& area) noexcept override;

    // Unbind the mask SRV before applying writes. A failed batch invalidates the
    // view until reinitialization. Recover by rebuilding the tactical alpha plane.
    HRESULT Apply();

    // Samples use linear address (x + y * width + Ring_Offset()) % (width * height).
    // x and y are relative to the tactical alpha origin. The view is borrowed.
    ID3D11ShaderResourceView* View() const noexcept;
    unsigned Ring_Offset() const noexcept;

private:
    struct State;
    std::unique_ptr<State> state;
};

} // namespace YR::Display
