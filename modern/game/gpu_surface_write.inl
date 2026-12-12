// SPDX-License-Identifier: GPL-3.0-or-later
// Included beside the color-only primitives in gpu_sprite_batch.cpp.

static bool Can_Queue_Surface_Write(Surface& dest)
{
    // A copy scope transfers the backing pixels as well as forwarding the
    // original draws. A replay or an escaped Lock must see immediate stores.
    return !copyScope && !batch.capturingTerrain && Can_Queue_Primitive(&dest) &&
        Requires_Access(&dest) && !pixelBorrows.Exposed(&dest) &&
        typeid(dest) == typeid(DSurface) && !dest.Is_Direct_Draw();
}

static bool Can_Snapshot_Surface(Surface& dest, const Surface& source)
{
    // Pan swaps the tile and composite roles after copying their CPU bases.
    // Only native memory surfaces have the synchronous lock contract here.
    return &source != TileSurface && Can_Queue_Surface_Write(dest) &&
        (typeid(source) == typeid(DSurface) || typeid(source) == typeid(BSurface)) &&
        !source.Is_Direct_Draw() && source.Bytes_Per_Pixel() == 2;
}

bool Try_Queue_Surface_Copy(Surface& dest, const Rect& destClip, Rect target,
    const Surface& source, const Rect& sourceClip, Rect samples, bool transparent)
{
    if (!Can_Snapshot_Surface(dest, source) ||
        !XSurface::Clip_Software_Copy(target, destClip, dest.Get_Rect(), samples, sourceClip, source.Get_Rect()))
        return false;
    target += destClip.Top_Left();
    samples += sourceClip.Top_Left();
    if (&source == &dest && samples == target) return true;

    // Resolve the read only. Overlapping self-copies also sample the old
    // pixels before any destination write. The batch owns every clipped row.
    const SpriteLockScope suppress(&source);
    Materialize(&source, &samples, "SurfaceCopy.source");
    const auto* pixels = static_cast<const unsigned char*>(source.Lock(samples.Top_Left()));
    if (!pixels) return false;
    BatchAppend append;
    try {
        const HudShapeDraw draw{target, pixels, nullptr, source.Stride(), 0, 0,
            SceneRasterMode::HudImage, transparent ? 1u : 0u};
        if (Append_Hud_Shape_Rows(draw, Store_Bytes, [](auto row) { batch.rows.push_back(row); })) {
            const auto command = Hud_Shape_Command(draw, append.firstRow, 0, 0);
            batch.pending.push_back({command, &dest, nullptr, 0, nullptr, 0, nullptr, 0});
            append.committed = true;
        }
    } catch (const std::bad_alloc&) {
        // BatchAppend restores the packet before the regular blit retries.
    }
    source.Unlock();
    return append.committed;
}
