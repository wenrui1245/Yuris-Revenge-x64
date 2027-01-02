// SPDX-License-Identifier: GPL-3.0-or-later
// A Z-only clear does not make older colors disposable. Prove that the
// following opaque TMP spans actually replace every pixel first.
// Work on a few dirty rectangles, never a viewport-sized coverage map.
namespace TerrainRepaint {
using Mode = SceneRasterMode;

bool Local(const Batch& b, const TerrainHistory& mapping, const PendingDraw& draw, const Surface* source,
    std::span<const Rect> areas = {})
{
    const auto& c = draw.command;
    if (draw.target.surface != source || b.Mirror(draw).surface || draw.afterWorld ||
        draw.actorPass != ECS::ActorPass::None || draw.selection.selected || draw.voxel ||
        c.voxelSlot != SpriteRasterCommand::NoVoxel || c.Ordered_RLE() || c.emission ||
        c.emissionPaletteOffset != SpriteRasterCommand::NoShade || !mapping.Mapped(draw)) return false;
    if (c.mode == Mode::DepthClear) return true;
    if (Is_Terrain(c.mode)) {
        // A depth-tested extra either skips a texel or supplies a new
        // opaque color with its Z. It cannot read a neighbor.
        if (Has_Terrain_Depth(c.mode) && c.depthWrite) return true;
        // A pan draws the exposed strip before ordinary dirty cells.
        // Flat tiles may only be crossed when disjoint.
        return !areas.empty() && std::ranges::none_of(areas, [&](const auto& area) {
            return area.Is_Overlapping(Bounds(c));
        });
    }
    return (c.mode == Mode::LitSprite || c.mode == Mode::IndexedSprite || c.mode == Mode::ShadowSprite) &&
        !Is_Hud_Art(c) && !(c.tint & 0xc0000000u);
}

bool Opaque(const Batch& b, const Rect& area, std::span<const PendingDraw> tiles, unsigned& extraBudget)
{
    // At a freshly cleared pixel, a TerrainDepth sample wins even at
    // Z=65535 unless a new opaque texel already replaced the old one.
    // A shoreline's bit mask selects the water/land tag, not coverage.
    // RasterizeTerrain and the ordinary path write color, Z and the new
    // tag for every winning span, including palette index zero. Only TMP
    // extras treat zero as transparent. A material-only marker never paints.
    constexpr unsigned MaxPixels = 256 * 256;
    if (area.Width <= 0 || area.Height <= 0 || unsigned(area.Width) > MaxPixels / unsigned(area.Height)) return false;
    const unsigned pixels = unsigned(area.Width * area.Height);
    std::uint64_t bits[MaxPixels / 64];
    const unsigned words = (pixels + 63) / 64;
    std::fill_n(bits, words, std::uint64_t{});
    if (pixels % 64) bits[words - 1] = ~std::uint64_t{} << (pixels % 64);
    bool hasExtras = false;
    for (const auto& draw : tiles) {
        const auto& c = draw.command;
        hasExtras |= c.mode == Mode::TerrainExtraDepth;
        if (c.mode != Mode::TerrainDepth || !c.depthWrite || c.Light_Only() || !Contains(area, Bounds(c))) continue;
        if (std::size_t(c.firstRow) + c.height > b.rows.size()) return false;
        for (unsigned y = 0; y < unsigned(c.height); ++y) {
            const auto& row = b.rows[c.firstRow + y];
            if (!row.pixelCount) continue;
            if (row.depthOffset == SpriteRasterRow::FlatDepth || row.pixelCount != row.rleSize ||
                row.firstColumn > unsigned(c.width) || row.pixelCount > unsigned(c.width) - row.firstColumn) return false;
            const unsigned left = (c.y - area.Y + y) * area.Width + (c.x - area.X) + row.firstColumn;
            const unsigned last = left + row.pixelCount - 1;
            const auto lo = ~std::uint64_t{} << (left % 64);
            const auto hi = ~std::uint64_t{} >> (63 - last % 64);
            if (left / 64 == last / 64) bits[left / 64] |= lo & hi;
            else {
                bits[left / 64] |= lo;
                for (auto i = left / 64 + 1; i < last / 64; ++i) bits[i] = ~std::uint64_t{};
                bits[last / 64] |= hi;
            }
        }
    }
    const auto full = [&] { return std::all_of(bits, bits + words, [](auto word) { return word == ~std::uint64_t{}; }); };
    if (full()) return true;
    if (!hasExtras || !extraBudget) return false;
    // A cliff can leave a small triangle between the base diamonds.
    // Only inspect extra art on an incomplete proof. Its zero index is
    // transparent, even when an adjacent base tile uses zero as a color.
    const auto* bytes = reinterpret_cast<const unsigned char*>(b.bytes.data());
    for (const auto& draw : tiles) {
        const auto& c = draw.command;
        if (c.mode != Mode::TerrainExtraDepth || !c.depthWrite || c.Light_Only() || !Contains(area, Bounds(c))) continue;
        if (std::size_t(c.firstRow) + c.height > b.rows.size()) return false;
        for (unsigned y = 0; y < unsigned(c.height); ++y) {
            const auto& row = b.rows[c.firstRow + y];
            if (!row.pixelCount) continue;
            if (row.depthOffset == SpriteRasterRow::FlatDepth || row.pixelCount != row.rleSize ||
                row.firstColumn > unsigned(c.width) || row.pixelCount > unsigned(c.width) - row.firstColumn ||
                std::size_t(row.rleOffset) + row.pixelCount > b.bytes.size() * sizeof(unsigned) ||
                row.pixelCount > extraBudget) return false;
            extraBudget -= row.pixelCount;
            const unsigned left = (c.y - area.Y + y) * area.Width + (c.x - area.X) + row.firstColumn;
            for (unsigned x = 0; x < row.pixelCount; ++x) {
                const auto at = left + x;
                if (bytes[row.rleOffset + x]) bits[at / 64] |= std::uint64_t{1} << (at % 64);
            }
        }
    }
    return full();
}

void Fold(Batch& b, const Surface* source, const Surface* dest, const Rect& view)
{
    auto& h = b.terrain;
    const std::size_t first = h.retainedCommands;
    if (!b.reusingTerrain || !h.id || !first ||
        b.pending.size() <= (std::max)(h.initialCommands + 256, h.nextRepaint) || first >= b.pending.size() ||
        b.pending.size() - first > 512 || b.pending[first].command.mode != Mode::DepthClear ||
        b.pending[first].command.firstRow < h.rows) return;
    // The tactical pan exchanges tile/composite and rotates the Z/A rings.
    // Validate surviving targets at their new screen positions, without
    // certifying the old mapping or changing any published stream offsets.
    auto mapping = h;
    if (b.pan.X || b.pan.Y) {
        if (h.composite != source || h.view != view || !DepthBuffer || !AlphaBuffer ||
            h.depth != DepthBuffer || h.alpha != AlphaBuffer) return;
        mapping.Bind_Rings();
    } else if (!h.Same_Mapping(dest, view)) return;
    FrameCost::Timer cost(FrameCost::TerrainCompact);
    const auto schedule = [&] {
        h.nextRepaint = (std::min)(h.initialCommands + h.GrowthLimit(), b.pending.size() + 128);
    };
    schedule();
    Rect covered[8];
    unsigned candidates = 0;
    auto tiles = first;
    while (tiles < b.pending.size() && b.pending[tiles].command.mode == Mode::DepthClear) {
        const auto& draw = b.pending[tiles];
        if (tiles - first == 8 || !Local(b, mapping, draw, source)) return;
        if (!draw.command.tint && Contains(view, Bounds(draw.command))) covered[candidates++] = Bounds(draw.command);
        ++tiles;
    }
    if (!candidates) return;
    auto end = tiles;
    while (end < b.pending.size() && Is_Terrain(b.pending[end].command.mode) &&
        Local(b, mapping, b.pending[end], source, {covered, candidates})) ++end;
    if (tiles == end) return;
    unsigned count = 0, extraBudget = 8192;
    for (unsigned i = 0; i < candidates; ++i) {
        const auto area = covered[i];
        if (Opaque(b, area, std::span(b.pending).subspan(tiles, end - tiles), extraBudget))
            covered[count++] = area;
    }
    if (!count) return;
    // Only pixel-local draws can be crossed. Never cross an ordered read,
    // a reflection, a foreign ring, or the already forwarded TMP prefix.
    auto start = first;
    while (start > h.detachedTiles && first - start < TerrainHistory::MaxExtraCommands &&
        Local(b, mapping, b.pending[start - 1], source, {covered, count})) --start;
    const auto oldEnd = b.pending.begin() + first;
    const auto kept = std::remove_if(b.pending.begin() + start, oldEnd, [&](const auto& draw) {
        const auto bounds = Bounds(draw.command);
        return std::any_of(covered, covered + count, [&](const Rect& r) { return Contains(r, bounds); });
    });
    if (kept == oldEnd) return;
    // Keep the append-only row/byte banks and the GPU's stable prefix.
    // The existing absolute storage budget reclaims dead blocks on demand.
    h.Changed_From(start);
    FrameCost::Add(FrameCost::TerrainRemoved, unsigned(oldEnd - kept));
    FrameCost::Add(FrameCost::TerrainCompactions);
    b.pending.erase(kept, oldEnd);
    schedule();
}
} // namespace TerrainRepaint
