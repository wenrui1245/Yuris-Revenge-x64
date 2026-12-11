// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <span>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;

namespace YR::Display {

enum class SpriteRasterMode : unsigned {
    Lit,
    Shadow,
    Spotlight,
};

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
    SpriteRasterMode mode = SpriteRasterMode::Lit;
    unsigned depthWrite = 1; // Depth-tested sprites can leave the depth plane unchanged.
};

struct SpriteRasterRow {
    static constexpr unsigned FlatDepth = 0xffffffffu;

    unsigned rleOffset; // Literal mask bytes in Spotlight mode, SHP RLE otherwise.
    unsigned rleSize;
    unsigned depthOffset;
    int baseZ = 0; // Absolute row depth when depthOffset is FlatDepth.
    int leadSkip = 0; // Source pixels clipped from the left of the RLE row.
};

struct SpriteRasterInput {
    unsigned width;
    unsigned height;
    std::span<const unsigned> pixels; // RGB565 in the low half, depth in the high half.
    std::span<const unsigned> alpha; // Required by Lit commands.
    std::span<const SpriteRasterCommand> commands;
    std::span<const SpriteRasterRow> rows;
    std::span<const unsigned> bytes; // Packed SHP, signed depth and spotlight mask bytes.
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
