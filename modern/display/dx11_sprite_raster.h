// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <span>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;

namespace YR::Display {

struct SpriteRasterCommand {
    int x;
    int y;
    int width;
    int height;
    unsigned firstRow;
    unsigned shadeOffset;
    unsigned paletteOffset;
    int baseZ;
    unsigned tint;
    unsigned darken = 0; // 1 halves the destination RGB565 and masks it with tint.
    unsigned depthWrite = 1; // Depth-tested sprites can leave the depth plane unchanged.
};

struct SpriteRasterRow {
    static constexpr unsigned FlatDepth = 0xffffffffu;

    unsigned rleOffset;
    unsigned rleSize;
    unsigned depthOffset;
    int baseZ = 0; // Absolute row depth when depthOffset is FlatDepth.
    int leadSkip = 0; // Source pixels clipped from the left of the RLE row.
};

struct SpriteRasterInput {
    unsigned width;
    unsigned height;
    std::span<const unsigned> pixels; // RGB565 in the low half, depth in the high half.
    std::span<const unsigned> alpha; // A shadow-only batch does not need Alpha.
    std::span<const SpriteRasterCommand> commands;
    std::span<const SpriteRasterRow> rows;
    std::span<const unsigned> bytes; // Packed SHP and signed depth bytes with byte offsets.
    std::span<const unsigned> tables; // Lit sprites use shade[alpha] and palette[index | shade].
};

class Dx11SpriteRaster {
public:
    Dx11SpriteRaster();
    ~Dx11SpriteRaster();

    // The returned view borrows the color/depth buffer until the next Render call.
    // Rendering and consuming the view belong to the same immediate context.
    ID3D11ShaderResourceView* Render(ID3D11Device& device, ID3D11DeviceContext& context,
        const SpriteRasterInput& input);

private:
    struct State;
    std::unique_ptr<State> state;
};

} // namespace YR::Display
