// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <span>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;

namespace YR::Display {

struct VoxelProjectionPart;

struct VoxelProjectionInput {
    std::span<const std::uint8_t> bytes;
    std::span<const std::uint8_t> normalShades;
    std::span<const std::uint8_t> palette;
    std::uint32_t startTable, endTable, columnData;
    std::uint32_t origin, stepX, stepY, stepZ;
    std::uint32_t xCount, yCount, zCount;
    std::int32_t startIndex, strideX, strideY;
    bool reverse, lighting;
    // A vehicle uses one scene slot, with parts in painter's order.
    std::span<const VoxelProjectionPart> parts{};
    std::span<const std::uint8_t> indexTranslation{};
    // Optional ground-gradient prefix of the clipped vehicle. The remaining
    // rows keep their bottom-anchored 90-degree gradient in the same draw.
    int groundRows{};
    int groundZAdjust{};
};

struct VoxelProjectionPart {
    VoxelProjectionInput layer;
    unsigned sourceX, sourceY, width, height;
    unsigned destX, destY;
};

class Dx11VoxelRaster {
public:
    static constexpr unsigned Width = 256;
    static constexpr unsigned Height = 256;
    static constexpr unsigned Pixels = Width * Height;
    static constexpr unsigned MaxLayers = 64;
    static constexpr unsigned MaxParts = 3;
    static constexpr unsigned MaxResidentModels = 256;
    static constexpr unsigned MaxResidentModelBytes = 64 * 1024 * 1024;

    Dx11VoxelRaster();
    ~Dx11VoxelRaster();

    // One 256x256 slot per input. The palette index is in the low eight bits.
    // Uses one D3D11 immediate context. The view is borrowed until the next Project.
    ID3D11ShaderResourceView* Project(ID3D11Device& device, ID3D11DeviceContext& context,
        std::span<const VoxelProjectionInput> projections);

#ifdef YR_DX11_VOXEL_CHECK
    struct ResidencyStats {
        unsigned models{};
        unsigned bytes{};
        std::uint64_t uploads{};
        std::uint64_t uploadedBytes{};
    };
    ResidencyStats Get_Residency_Stats() const;
#endif

private:
    struct State;
    std::unique_ptr<State> state;
};

bool Is_Valid_Voxel_Projection(const VoxelProjectionInput& input);
void Replay_Voxel_Projection(const VoxelProjectionInput& input,
    std::span<std::uint8_t, Dx11VoxelRaster::Pixels> pixels);

} // namespace YR::Display
