// SPDX-License-Identifier: GPL-3.0-or-later
// Rejoin TMPs cut by a single-axis scroll. Only the freshly appended rows
// are writable. Published commands, retained descriptors and their source
// banks can still be in use by the other frame.
struct TerrainSeam {
    using Mode = SceneRasterMode;
    static constexpr unsigned MaxPixels = 128 * 1024;
    Rect strip{0, 0, 0, 0};
    unsigned slots[512]{};
    std::uint64_t touched[MaxPixels / 64]{};
    std::size_t next{};
    unsigned remaining{};
    bool active{}, horizontal{}, before{};

    void Start(const Rect& view, const Rect& moved, Point2D shift)
    {
        active = false;
        if (bool(shift.X) == bool(shift.Y) || moved != Intersect(view, view + shift)) return;
        horizontal = shift.X != 0;
        const int delta = horizontal ? shift.X : shift.Y;
        before = delta > 0;
        strip = view;
        if (horizontal) {
            strip.Width -= moved.Width;
            if (!before) strip.X += moved.Width;
        } else {
            strip.Height -= moved.Height;
            if (!before) strip.Y += moved.Height;
        }
        if (!strip.Is_Valid() || unsigned(strip.Width) > MaxPixels / unsigned(strip.Height)) return;
        std::fill_n(slots, std::size(slots), 0u);
        std::fill_n(touched, (strip.Width * strip.Height + 63) / 64, std::uint64_t{});
        remaining = 512;
        active = true;
    }

    unsigned& Slot(const SpriteRasterCommand& c)
    {
        const unsigned key = horizontal ? c.y + 31u * c.height : c.x + 31u * c.width;
        return slots[key % std::size(slots)];
    }

    // Piggyback on pan compaction. Only pixel-local work may be crossed
    // when an exposed piece moves into its neighbour's command slot.
    void Remember(const SpriteRasterCommand& c, std::size_t index)
    {
        if (c.mode != Mode::TerrainDepth) {
            if (!Is_Terrain(c.mode) && c.mode != Mode::DepthClear &&
                ((c.mode != Mode::LitSprite && c.mode != Mode::IndexedSprite && c.mode != Mode::ShadowSprite) ||
                    c.Ordered_RLE() || (c.tint & 0xc0000000u))) active = false;
            return;
        }
        if (horizontal ? (before ? c.x == strip.X + strip.Width : c.x + c.width == strip.X)
                       : (before ? c.y == strip.Y + strip.Height : c.y + c.height == strip.Y))
            Slot(c) = unsigned(index) + 1;
    }

    // Even rejected draws block later pieces. Record actual covered pixels,
    // not overlapping diamond bounding boxes. Transparent extras may only
    // overestimate coverage. No viewport-sized scratch or sorting.
    bool First(const Batch& b, const SpriteRasterCommand& c)
    {
        bool fresh = true;
        for (int y = 0; y < c.height; ++y) {
            const auto& r = b.rows[c.firstRow + y];
            if (!r.pixelCount) continue;
            if (r.firstColumn > unsigned(c.width) || r.pixelCount > unsigned(c.width) - r.firstColumn ||
                r.pixelCount > 64) {
                active = false;
                return false;
            }
            const unsigned at = (c.y + y - strip.Y) * strip.Width + c.x - strip.X + r.firstColumn;
            const auto mask = ~std::uint64_t{} >> (64 - r.pixelCount);
            const auto start = at % 64;
            auto* bits = touched + at / 64;
            fresh &= !(bits[0] & (mask << start));
            bits[0] |= mask << start;
            if (start + r.pixelCount > 64) {
                const auto tail = mask >> (64 - start);
                fresh &= !(bits[1] & tail);
                bits[1] |= tail;
            }
        }
        return fresh;
    }

    // The two physical rings move independently of color. A contiguous
    // image alone is insufficient to preserve later software replay.
    static bool Adjacent(const ReplayTarget& a, const ReplayTarget& b, int dx, int dy)
    {
        return a.surface == TileSurface && b.surface == a.surface && a.pixels && a.depth && a.alpha &&
            a.pitch == b.pitch && a.depthStride == b.depthStride && a.alphaStride == b.alphaStride &&
            a.pixels + dy * (a.pitch / 2) + dx == b.pixels &&
            Blit_Wrap_Z_Buffer(Depth_Row(a.depth, a.depthStride, dy) + dx) == b.depth &&
            Blit_Wrap_A_Buffer(Alpha_Row(a.alpha, a.alphaStride, dy) + dx) == b.alpha;
    }

    // The same art may have been stored at a new offset after packing.
    // Extend only from the fresh plane and compare all bytes reused for
    // the old part, never infer equality from a tile type or an address.
    bool Continuous(const Batch& b, unsigned& left, unsigned width, unsigned right, unsigned count) const
    {
        if (std::size_t(left) + width == right) return true;
        const auto extent = b.bytes.size() * sizeof(unsigned);
        if (std::size_t(left) + width > extent || std::size_t(right) + count > extent) return false;
        const auto* data = reinterpret_cast<const unsigned char*>(b.bytes.data());
        if (before)
            return std::size_t(left) + width + count <= extent && !std::memcmp(data + left + width, data + right, count);
        if (right < width || std::memcmp(data + right - width, data + left, width)) return false;
        left = right - width;
        return true;
    }

    bool Join_Row(const Batch& b, SpriteRasterRow& a, const SpriteRasterRow& r, unsigned left) const
    {
        if (!r.pixelCount) return true;
        if (!a.pixelCount) {
            a = r;
            a.firstColumn += left;
            return true;
        }
        if (a.firstColumn + a.pixelCount != left || r.firstColumn ||
            bool(a.baseZ) != bool(r.baseZ) || (a.baseZ && a.Water_Bit() + a.pixelCount != r.Water_Bit()) ||
            !Continuous(b, a.rleOffset, a.pixelCount, r.rleOffset, r.pixelCount) ||
            !Continuous(b, a.depthOffset, a.pixelCount, r.depthOffset, r.pixelCount)) return false;
        a.pixelCount += r.pixelCount;
        a.rleSize = a.pixelCount;
        return true;
    }

    void Append(Batch& b, std::size_t firstRow) noexcept
    {
        auto& h = b.terrain;
        const auto last = b.pending.size() - 1;
        if (!remaining || !h.retainedCommands || h.tile || h.composite != TileSurface || h.depth != DepthBuffer ||
            h.alpha != AlphaBuffer || next > last || last - next > 8) {
            active = false;
            return;
        }
        --remaining;
        // A dirty-cell Z clear on the moved part is independent. Any
        // other intervening command ends the seam pass for this frame.
        for (; next < last; ++next) {
            const auto& c = b.pending[next].command;
            if (c.mode != Mode::DepthClear || Bounds(c).Is_Overlapping(strip)) {
                active = false;
                return;
            }
        }
        ++next;
        const auto& incoming = b.pending.back();
        const auto& c = incoming.command;
        if (!Bounds(c).Is_Overlapping(strip)) return;
        if (!Contains(strip, Bounds(c))) {
            active = false;
            return;
        }
        if (!First(b, c) || c.mode != Mode::TerrainDepth || c.firstRow != firstRow ||
            firstRow + c.height != b.rows.size()) return;
        const auto slot = Slot(c) - 1;
        if (slot >= h.retainedCommands || slot >= last) return;
        auto& prior = b.pending[slot];
        const auto plain = [&](const PendingDraw& draw) {
            return !draw.afterWorld && draw.actorPass == ECS::ActorPass::None && !draw.selection.selected &&
                !draw.retainTerrainMaterial && !b.Mirror(draw).surface && !draw.voxel;
        };
        if (!plain(prior) || !plain(incoming)) return;
        const auto& l = before ? incoming : prior;
        const auto& r = before ? prior : incoming;
        const auto& a = l.command;
        const auto& z = r.command;
        const int dx = horizontal ? a.width : 0, dy = horizontal ? 0 : a.height;
        if (a.x + dx != z.x || a.y + dy != z.y || (horizontal ? a.height != z.height : a.width != z.width) ||
            dx + z.width > TerrainDiamondWidth || dy + z.height > TerrainDiamondRows) return;
        auto full = a;
        full.x = z.x;
        full.y = z.y;
        full.width = z.width;
        full.height = z.height;
        full.firstRow = z.firstRow;
        if (std::memcmp(&full, &z, sizeof(full)) || !Adjacent(l.target, r.target, dx, dy)) return;
        SpriteRasterRow rows[TerrainDiamondRows];
        std::copy_n(b.rows.data() + a.firstRow, a.height, rows);
        if (horizontal) {
            for (int y = 0; y < z.height; ++y)
                if (!Join_Row(b, rows[y], b.rows[z.firstRow + y], dx)) return;
        } else {
            std::copy_n(b.rows.data() + z.firstRow, z.height, rows + dy);
            if (firstRow + dy + z.height > TerrainHistory::MaxRows) return;
            try { b.rows.resize(firstRow + dy + z.height); }
            catch (const std::bad_alloc&) { return; }
        }
        full = a;
        full.firstRow = unsigned(firstRow);
        full.width = dx + z.width;
        full.height = dy + z.height;
        std::copy_n(rows, full.height, b.rows.data() + firstRow);
        h.Changed_From(slot);
        prior.target = l.target;
        prior.command = full;
        b.pending.pop_back();
        --next;
        FrameCost::Add(FrameCost::TerrainRemoved);
    }
};

static thread_local TerrainSeam terrainSeam;
