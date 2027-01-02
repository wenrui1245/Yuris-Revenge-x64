// SPDX-License-Identifier: GPL-3.0-or-later
// Ordinary final copies can omit a few command-bar rows. Keep those source
// pixels readable without replaying the HUD's in-copy pixels or predecessors.
static bool Hud_Tail_Candidate(const PendingDraw& pending, const Surface* source, const Rect& copy)
{
    const auto& c = pending.command;
    const auto bottom = copy.Y + copy.Height;
    // A selection panel can straddle the same boundary as its button art.
    // These foreground masks have an independent row descriptor per scanline.
    // Leave scaled images, shared-row fills and world commands on full replay.
    const bool indexed = c.mode == SceneRasterMode::IndexedSprite && Is_Hud_Art(c);
    const bool mask = pending.afterWorld && pending.actorPass == ECS::ActorPass::None &&
        ((c.mode == SceneRasterMode::HudImage && !c.paletteOffset) ||
         c.mode == SceneRasterMode::GlyphMask || c.mode == SceneRasterMode::GlyphAlpha);
    return (indexed || mask) && pending.target.surface == source && !c.depthWrite &&
        !pending.target.pixels && !pending.target.depth && !pending.target.alpha && !batch.Mirror(pending).surface &&
        !pending.voxel && !pending.terrainCopy && !c.Ordered_RLE() && !c.lightStride && !c.emission &&
        c.emissionPaletteOffset == SpriteRasterCommand::NoShade && c.voxelSlot == SpriteRasterCommand::NoVoxel &&
        Contains(source->Get_Rect(), Bounds(c)) && c.x >= copy.X && c.width <= copy.Width - (c.x - copy.X) &&
        c.y >= copy.Y && c.y < bottom && c.height > bottom - c.y &&
        std::size_t(c.firstRow) + c.height <= batch.rows.size() &&
        (!indexed || std::uint64_t(c.paletteOffset) + 256u <= batch.tables.size());
}

static bool Resolve_Hud_Tails(const Surface* source, const Rect& copy, std::size_t contained,
    ReplayRange tails, const Rect& area)
{
    if (batch.base.Tracks(source) && area.Is_Overlapping(batch.base.copiedView)) return false;
    // The copy already proved the forwarded terrain prefix is inside the
    // viewport. Only examine the undecided suffix for other tail writers.
    for (const auto& pending : std::span(batch.pending).first(tails.last + 1).subspan(contained)) {
        if (!Overlaps(Coverage_On(pending, source), Rect_Coverage(area))) continue;
        if (!pending.selection.selected || !Hud_Tail_Candidate(pending, source, copy)) return false;
    }
    const SpriteLockScope suppress(source);
    auto* pixels = static_cast<unsigned short*>(source->Lock());
    if (!pixels) return false; // No command or pixel has changed yet.
    const int pitch = source->Stride() / 2;
    const int bottom = copy.Y + copy.Height;
    // All storage and the sole lock are ready. HUD row replay allocates
    // nothing and cannot fail halfway through this ordered source-only cut.
    for (auto& pending : std::span(batch.pending).subspan(tails.first, tails.last - tails.first + 1)) {
        if (!pending.selection.selected) continue;
        auto tail = pending.command;
        const int kept = bottom - tail.y;
        tail.y = bottom;
        tail.height -= kept;
        tail.firstRow += unsigned(kept);
        Damage_Terrain_Base(source, Bounds(tail));
        Replay_Mask(pixels + std::size_t(tail.y) * pitch + tail.x, pitch, tail);
        pending.command.height = kept;
        pending.selection.selected = false;
    }
    source->Unlock();
    return true;
}
