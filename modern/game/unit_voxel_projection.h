// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "_voxel.h"
#include "voxdrsys.h"
#include "display/dx11_voxel_raster.h"

#include <algorithm>
#include <array>

namespace YR::Display {

class UnitVoxelProjection {
public:
    UnitVoxelProjection() = default;
    UnitVoxelProjection(const UnitVoxelProjection&) = delete;
    UnitVoxelProjection& operator=(const UnitVoxelProjection&) = delete;

    bool Add(const VoxelDataStruct& model, int frame, const Matrix3D& matrix, const Point2D& anchor,
        const Rect& atlas)
    {
        auto* voxel = model.VoxLib;
        auto* motion = model.MotLib;
        if (!voxel || !motion) return true; // Draw_Voxel skips missing parts.
        if (count == parts.size() || voxel->Load_Failed() || voxel->Get_Layer_Count() != 1
            || static_cast<unsigned>(voxel->Get_Layer(0).InfoIndex) >= voxel->Get_Layer_Info_Count()
            || motion->Load_Failed() || motion->Get_Layer_Count() < 1 || motion->Get_Frame_Count() < 1) return false;

        VoxelDrawSystem::Begin_Dx11_Projection();
        VoxelDrawSystem::Prep_For_Object(voxel, 0, 0, VoxelCameraMatrix * (matrix * motion->Get_Layer_Matrix(0, frame)));
        SurfaceRegion region;
        auto& part = parts[count];
        if (!VoxelDrawSystem::Prepare_Dx11_Projection(part.layer, region)) return false;

        const Rect dest(anchor + region.Point, region.Bounds.Width, region.Bounds.Height);
        if (!region.Bounds.Is_Valid() || Intersect(region.Bounds, atlas) != region.Bounds
            || Intersect(dest, atlas) != dest) return false;
        part.sourceX = region.Bounds.X;
        part.sourceY = region.Bounds.Y;
        part.width = region.Bounds.Width;
        part.height = region.Bounds.Height;
        part.destX = dest.X;
        part.destY = dest.Y;
        bounds = Union(bounds, dest);
        if (part.layer.lighting) {
            VoxelDrawSystem::Precalculate_Light(voxel, 0, 0, matrix, VoxelCameraMatrix, VoxelLightSource, 3.0f);
            // The next part overwrites the legacy normal table.
            std::copy_n(part.layer.normalShades.begin(), normalShades[count].size(), normalShades[count].begin());
            part.layer.normalShades = normalShades[count];
        }
        ++count;
        return true;
    }

    const Rect& Bounds() const { return bounds; }
    VoxelProjectionInput View(const unsigned char* translation) const
    {
        VoxelProjectionInput input{};
        input.parts = {parts.data(), count};
        input.indexTranslation = {translation, 256};
        return input;
    }

private:
    std::array<VoxelProjectionPart, Dx11VoxelRaster::MaxParts> parts;
    std::array<std::array<std::uint8_t, 256>, Dx11VoxelRaster::MaxParts> normalShades;
    unsigned count = 0;
    Rect bounds = RECT_NONE;
};

} // namespace YR::Display
