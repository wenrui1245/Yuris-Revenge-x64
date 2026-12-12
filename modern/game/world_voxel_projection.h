// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "_alpha.h"
#include "_zbuffer.h"
#include "blit.h"
#include "bsurface.h"
#include "lightcon.h"
#include "rlerle.h"
#include "techno.h"
#include "tactical.h"
#include "_tactica.h"
#include "_rect.h"
#include "game/gpu_shroud.h"
#include "game/gpu_sprite_batch.h"
#include "game/unit_voxel_projection.h"

namespace YR::Display {

// An unsupported visual or a full batch needs the first indexed pose, even
// when it was initially GPU-only. Replay that immutable snapshot once into
// the legacy cache. Keep the temporary image off the normal draw stack.
__declspec(noinline) inline StaticBufferClass::Entry* Materialize_World_Voxel(const CachedUnitVoxelPart& pose,
    const VoxelLibrary& model, VoxelIndexClass& cache, int key)
{
    const Rect atlas(0, 0, Dx11VoxelRaster::Width, Dx11VoxelRaster::Height);
    const SurfaceRegion region{{pose.offsetX, pose.offsetY}, {pose.sourceX, pose.sourceY, pose.width, pose.height}};
    if (Intersect(atlas, region.Bounds) != region.Bounds) return nullptr;
    const VoxelProjectionPart part{pose.layer, 0, 0, Dx11VoxelRaster::Width, Dx11VoxelRaster::Height, 0, 0, pose.extra};
    VoxelProjectionInput projection{};
    projection.parts = {&part, 1};
    std::array<std::uint8_t, Dx11VoxelRaster::Pixels + 2> pixels;
    Replay_Voxel_Projection(projection, std::span(pixels).first<Dx11VoxelRaster::Pixels>());
    // The legacy line compressor peeks beyond the last zero run.
    pixels[Dx11VoxelRaster::Pixels] = pixels[Dx11VoxelRaster::Pixels + 1] = 1;
    BSurface surface(atlas.Width, atlas.Height, 1, pixels.data());
    auto* entry = VoxelStaticBuffer.Add(surface, region);
    if (!entry || !cache.Add_Index(key, entry)) {
        ObjectTypeClass::Clear_Voxel_Indexes();
        entry = VoxelStaticBuffer.Add(surface, region);
        if (entry) cache.Add_Index(key, entry);
    } else {
        UnitVoxelPoses.Remember_Materialized(*entry, model, cache, key, pose, region);
    }
    return entry;
}

// RLE_Blit anchors a cached pose to its original bottom, even if the clip
// removes rows there. The ordinary Bit_Blit path uses the visible bottom.
inline bool Queue_Cached_World_Voxel(Surface& target, const Rect& area, int bottom, const Rect& source,
    const VoxelProjectionInput& projection, const RLEBlitter* blitter, int adjust,
    ZGradientType gradient, int brightness, unsigned short tint)
{
    const auto* lit = dynamic_cast<const RLEBlitTransXlatAlphaZRead<unsigned short>*>(blitter);
    if (!lit || !DepthBuffer || !AlphaBuffer || target.Bytes_Per_Pixel() != 2) return false;
    const auto& z = DepthBuffer->Get_Bounds();
    const auto& a = AlphaBuffer->Get_Bounds();
    if (Intersect(area, Rect(0, z.Y, z.Width, z.Height)) != area
        || Intersect(area, Rect(0, a.Y, a.Width, a.Height)) != area) return false;

    SpriteCaptureGuard capture(target, true);
    if (!capture) return false;
    SpriteDraw draw{};
    draw.dest = &target;
    draw.destPixels = static_cast<unsigned short*>(target.Lock(area.Top_Left()));
    if (!draw.destPixels) return false;
    draw.pitch = target.Stride();
    draw.x = area.X;
    draw.y = area.Y;
    draw.width = area.Width;
    draw.height = area.Height;
    draw.depth = reinterpret_cast<unsigned short*>(DepthBuffer->Get_Buffer_Offset({area.X, area.Y - z.Y}));
    draw.depthStride = DepthBuffer->Get_Buffer_Width();
    draw.alpha = reinterpret_cast<unsigned short*>(Shroud_Offset(*AlphaBuffer, {area.X, area.Y - a.Y},
        area.Width, area.Height, true));
    draw.alphaStride = AlphaBuffer->Get_Buffer_Width();
    draw.shadeTable = lit->Gpu_Alpha_Table(brightness);
    draw.palette = lit->Gpu_Palette();
    draw.paletteSize = lit->Gpu_Palette_Size();
    draw.tint = tint;
    const auto& grad = ZGradients[gradient];
    draw.zStepDenominator = grad.StepDenominator;
    draw.zStepNumerator = grad.StepNumerator;
    draw.zWrapIncrement = grad.WrapIncrement;
    const int anchor = grad.IsTopDown ? area.Y : bottom - 1;
    draw.baseZ = static_cast<unsigned short>(DepthBuffer->Get_Scroll_Delta(anchor - z.Y)) + adjust;
    if (grad.IsTopDown) {
        draw.baseZ = draw.baseZ / grad.LineIncrement * grad.LineIncrement;
    } else {
        const int rows = bottom - area.Y;
        const int ratio = grad.StepNumerator / grad.StepDenominator;
        draw.baseZ = draw.baseZ / ratio * ratio - rows / ratio;
        draw.zFraction = grad.StepNumerator - rows % ratio;
        if (draw.zFraction == grad.StepNumerator) {
            draw.zFraction = 0;
            draw.baseZ += grad.WrapIncrement;
        }
    }
    const bool queued = Try_Queue_Voxel(draw, projection, source);
    target.Unlock();
    return queued;
}

inline bool Try_Queue_World_Voxel(const TechnoClass& object, Surface& target, const VoxelDataStruct& model,
    int frame, const Matrix3D& matrix, const CachedUnitVoxelPart* pose, const VoxelIndexClass* cache, int key,
    Rect clip, const Point2D& point, ShapeFlags_Type flags, int brightness, unsigned short tint)
{
    VoxelProjectionPart part{};
    SurfaceRegion region;
    if (pose) {
        part.layer = pose->layer;
        part.extra = pose->extra;
        region.Point = Point2D(pose->offsetX, pose->offsetY);
        region.Bounds = Rect(pose->sourceX, pose->sourceY, pose->width, pose->height);
    } else {
        if (!model.VoxLib || !model.MotLib
            || (key != -1 && !UnitVoxelPoses.Can_Remember_Direct(*cache, key, *model.VoxLib))
            || !Begin_Voxel_Part(*model.VoxLib, *model.MotLib, frame, matrix)
            || !Prepare_Unit_Voxel_Part(*model.VoxLib, part.layer, part.extra, region)) return false;
    }

    const Rect atlas(0, 0, Dx11VoxelRaster::Width, Dx11VoxelRaster::Height);
    // Only a freshly rendered object establishes or applies the waterline.
    // A cached draw uses Techno_Blit_Voxel's original clip and bottom.
    if (!pose && object.SinkingYOffset > 0) {
        clip = Intersect(clip, Rect(0, 0, TacticalRect.Width, object.SinkingYOffset - TacticalMap->TacPixelY));
    }
    const auto commitWaterline = [&] {
        if (!pose && object.IsSinking && object.SinkingYOffset <= 0) {
            const_cast<TechnoClass&>(object).SinkingYOffset =
                TacticalMap->TacPixelY + point.Y + region.Point.Y + region.Bounds.Height;
        }
    };
    Rect source = region.Bounds;
    Rect dest(region.Point + point, source.Width, source.Height);
    const int bottom = clip.Y + dest.Y + dest.Height;
    const bool visible = XSurface::Clip_Software_Copy(dest, clip, target.Get_Rect(), source, atlas, atlas);
    if (!visible && (pose || !cache || key == -1)) {
        commitWaterline();
        return true;
    }

    auto* converter = object.GetRemapColour();
    if (!converter) return false;
    VoxelProjectionInput direct{};
    if (part.extra.count) {
        part.width = atlas.Width;
        part.height = atlas.Height;
        direct.parts = {&part, 1};
    }
    const auto& projection = part.extra.count ? direct : part.layer;
    if (pose) {
        return Queue_Cached_World_Voxel(target, dest + clip.Top_Left(), bottom, source, projection,
            converter->RLEBlitter_From_Flags(flags), object.Get_Z_Adjust(), object.Get_Z_Gradient(), brightness, tint);
    }
    if (part.layer.lighting) {
        VoxelDrawSystem::Precalculate_Light(model.VoxLib, 0, 0, matrix, VoxelCameraMatrix, VoxelLightSource, 3.0f);
    }
    if (visible) {
        if (!Try_Queue_Voxel_Blit(target, clip, dest.Top_Left(), source, projection, converter->Blitter_From_Flags(flags),
                object.Get_Z_Adjust(), object.Get_Z_Gradient(), brightness, tint)) return false;
    } else if (!Is_Valid_Voxel_Projection(projection)) {
        return false;
    }
    // Blit_Block can clip away the entire image after the original pose has
    // already been rasterized. A later same-key draw must see that pose too.
    if (cache && key != -1) UnitVoxelPoses.Remember_Direct(*cache, key, *model.VoxLib, part, region);
    commitWaterline();
    converter->Set_Remap(nullptr);
    return true;
}

} // namespace YR::Display
