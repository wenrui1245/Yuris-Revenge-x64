// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "_voxel.h"
#include "voxdrsys.h"
#include "display/dx11_voxel_raster.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace YR::Display {

struct CachedUnitVoxelPart {
    VoxelProjectionInput layer;
    int offsetX, offsetY;
    int sourceX, sourceY, width, height;
};

// Game draw thread only. A slot supplements an existing RLE entry and has no
// bearing on its lifetime, key or allocation. A collision falls back to RLE.
class UnitVoxelPoseCache {
public:
    void Remember(const StaticBufferClass::Entry& entry, const VoxelLibrary& model, const SurfaceRegion& rendered)
    {
        VoxelProjectionInput layer{};
        SurfaceRegion region;
        if (!VoxelDrawSystem::Prepare_Dx11_Projection(layer, region)
            || region.Point != rendered.Point || region.Bounds != rendered.Bounds
            || !Is_Valid_Voxel_Projection(layer)) return;

        if (layer.lighting) {
            // Normally shared by every lit VXL. Keep the colors used by the
            // RLE entry even if the global VPL is subsequently overwritten.
            if (!hasPalette || std::memcmp(palette.data(), layer.palette.data(), palette.size()) != 0) {
                Invalidate();
                std::ranges::copy(layer.palette, palette.begin());
                hasPalette = true;
            }
            layer.palette = palette;
        }

        auto& slot = Slot_For(entry);
        slot.entry = &entry;
        slot.model = &model;
        slot.generation = generation;
        auto& modelSlot = Model_Slot(model);
        if (modelSlot.model != &model) {
            modelSlot.model = &model;
            ++modelSlot.generation;
        }
        slot.modelGeneration = modelSlot.generation;
        if (layer.lighting) {
            std::ranges::copy(layer.normalShades, slot.normalShades.begin());
            layer.normalShades = slot.normalShades;
        } else {
            layer.normalShades = {};
            layer.palette = {};
        }
        slot.part = {layer, region.Point.X, region.Point.Y, region.Bounds.X, region.Bounds.Y,
            region.Bounds.Width, region.Bounds.Height};
    }

    const CachedUnitVoxelPart* Find(const StaticBufferClass::Entry& entry, const VoxelLibrary* model)
    {
        const auto& slot = Slot_For(entry);
        if (!model || slot.generation != generation || slot.entry != &entry || slot.model != model) return nullptr;
        const auto& modelSlot = Model_Slot(*model);
        return modelSlot.model == model && modelSlot.generation == slot.modelGeneration ? &slot.part : nullptr;
    }

    void Invalidate()
    {
        ++generation;
        hasPalette = false;
    }

    void Invalidate_Model(const VoxelLibrary& model)
    {
        // A borrowed VXL span becomes inaccessible without scanning pose slots
        // or affecting the history of any other loaded asset.
        auto& modelSlot = Model_Slot(model);
        if (modelSlot.model == &model) modelSlot.model = nullptr;
    }

private:
    struct Slot {
        const StaticBufferClass::Entry* entry;
        const VoxelLibrary* model;
        std::uint64_t generation;
        std::uint64_t modelGeneration;
        CachedUnitVoxelPart part;
        std::array<std::uint8_t, VOXEL_PALETTE_SIZE> normalShades;
    };
    struct ModelSlot {
        const VoxelLibrary* model;
        std::uint64_t generation;
    };

    static std::size_t Index(const void* pointer)
    {
        auto address = reinterpret_cast<std::uintptr_t>(pointer);
        address ^= address >> 17;
        address *= 0x9e3779b97f4a7c15ULL;
        return address >> (64 - IndexBits);
    }

    Slot& Slot_For(const StaticBufferClass::Entry& entry) { return slots[Index(&entry)]; }
    ModelSlot& Model_Slot(const VoxelLibrary& model) { return models[Index(&model)]; }

    static constexpr unsigned IndexBits = 10;
    std::array<Slot, 1u << IndexBits> slots{};
    std::array<ModelSlot, 1u << IndexBits> models{};
    std::array<std::uint8_t, MAX_PALETTE_LOOKUP_ENTRIES * VOXEL_PALETTE_SIZE> palette;
    std::uint64_t generation = 1;
    bool hasPalette = false;
};

extern UnitVoxelPoseCache UnitVoxelPoses;
void Invalidate_Unit_Voxel_Poses();
void Invalidate_Unit_Voxel_Model(const VoxelLibrary& model);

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
        return Add_Prepared(*voxel, anchor, atlas, &matrix);
    }

    // A cold shadow has just rendered its contour. Reuse the same transform
    // and lights before the next Draw_A_VXL overwrites the legacy tables.
    bool Add_Prepared(VoxelLibrary& voxel, const Point2D& anchor, const Rect& atlas, const Matrix3D* matrix = nullptr)
    {
        VoxelProjectionInput layer{};
        SurfaceRegion region;
        if (count == parts.size() || voxel.Get_Layer_Count() != 1
            || !VoxelDrawSystem::Prepare_Dx11_Projection(layer, region)) return false;
        if (layer.lighting) {
            if (matrix) {
                VoxelDrawSystem::Precalculate_Light(&voxel, 0, 0, *matrix, VoxelCameraMatrix, VoxelLightSource, 3.0f);
            }
            // The next part overwrites the legacy normal table.
            std::copy_n(layer.normalShades.begin(), normalShades[count].size(), normalShades[count].begin());
            layer.normalShades = normalShades[count];
        }
        return Add({layer, region.Point.X, region.Point.Y, region.Bounds.X, region.Bounds.Y,
            region.Bounds.Width, region.Bounds.Height}, anchor, atlas);
    }

    bool Add(const CachedUnitVoxelPart& part, const Point2D& anchor, const Rect& atlas)
    {
        const Rect source(part.sourceX, part.sourceY, part.width, part.height);
        const Rect dest(anchor + Point2D(part.offsetX, part.offsetY), part.width, part.height);
        if (count == parts.size() || !source.Is_Valid() || Intersect(source, atlas) != source
            || Intersect(dest, atlas) != dest) return false;
        parts[count++] = {part.layer, static_cast<unsigned>(part.sourceX), static_cast<unsigned>(part.sourceY),
            static_cast<unsigned>(part.width), static_cast<unsigned>(part.height),
            static_cast<unsigned>(dest.X), static_cast<unsigned>(dest.Y)};
        bounds = Union(bounds, dest);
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
