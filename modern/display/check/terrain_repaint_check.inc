// SPDX-License-Identifier: GPL-3.0-or-later
// Real retained-TMP fixture. Only command slots may be reclaimed; the row,
// byte and palette banks remain append-only through these small dirty frames.
const auto checkTerrainRepaint = [&]() -> bool {
    constexpr unsigned Frames = 144; // Two appended draws cross initial + 256.
    enum class Paint { Dry, Sea, Shore, Extra, Marker };
    struct Case { Paint paint; bool gap; };
    constexpr Case cases[] = {{Paint::Dry, false}, {Paint::Dry, true}, {Paint::Sea, false},
        {Paint::Shore, false}, {Paint::Shore, true}, {Paint::Extra, false}, {Paint::Extra, true},
        {Paint::Marker, false}};
    for (const bool pan : {false, true}) for (const auto [paint, gap] : cases) {
        batch.frameActive = false;
        Clear_Batch();
        published.commands.clear();
        Tactical::DirtyAreas.Clear();
        camera(0, 0);
        CHECK(reset(0));
        batch.frameActive = true;
        CHECK(Begin_Terrain_Frame(View, false));
        LogicalSurface = TileSurface;
        tactical.Render_Tiles(RECT_NONE, RECT_NONE, true);
        const bool marker = paint == Paint::Marker;
        const bool extra = paint == Paint::Extra;
        const bool mixed = paint == Paint::Shore || extra || marker;
        const auto maskBit = unsigned(batch.bytes.size()) * 32;
        // Save the mask in the same retained bank as the original tiles.
        if (mixed) batch.bytes.insert(batch.bytes.end(), 2, 0x55555555u);
        const auto cliff = unsigned(batch.bytes.size()) * 4;
        if (extra) {
            batch.bytes.insert(batch.bytes.end(), 16, 0x01010101u);
            if (gap) batch.bytes[cliff / 4] &= ~0xff00u;
        }
        CHECK(blit() && publish(initial));

        PendingDraw sample{};
        SpriteRasterRow span{};
        bool found{};
        const auto* bytes = reinterpret_cast<const unsigned char*>(batch.bytes.data());
        for (const auto& pending : batch.pending) {
            const auto& c = pending.command;
            if (c.mode != SceneRasterMode::TerrainDepth || c.Water_Material() || c.Light_Only() ||
                !pending.target.pixels || !pending.target.depth || !pending.target.alpha) continue;
            for (int y = 0; y < c.height && !found; ++y) {
                const auto& row = batch.rows[c.firstRow + y];
                if (row.pixelCount < 3 || row.depthOffset == SpriteRasterRow::FlatDepth) continue;
                // Select a real span whose terrain won the reference frame;
                // the fixture's smudge must not be erased by this repaint.
                const int x = c.x + int(row.firstColumn), worldY = c.y + y;
                bool same = true;
                for (unsigned col = 0; col < row.pixelCount; ++col) {
                    const auto index = bytes[row.rleOffset + col] | batch.tables[c.shadeOffset + 127];
                    const auto color = batch.tables[c.paletteOffset + index];
                    const auto z = (unsigned(c.baseZ) + bytes[row.depthOffset + col]) & 0xffffu;
                    if (initial[std::size_t(worldY) * Width + x + col] != ((z << 16) | color)) {
                        same = false;
                        break;
                    }
                }
                if (!same) continue;
                sample = pending;
                sample.command.x = x;
                sample.command.y = worldY;
                sample.command.width = int(row.pixelCount);
                sample.command.height = 1;
                sample.target.pixels += y * (sample.target.pitch / 2) + row.firstColumn;
                sample.target.depth = reinterpret_cast<unsigned short*>(DepthBuffer->Get_Buffer_Offset({x, worldY - Top}));
                sample.target.alpha = reinterpret_cast<unsigned short*>(AlphaBuffer->Get_Buffer_Offset({x, worldY - Top}));
                sample.mirror = {};
                sample.terrainCopy = false;
                sample.mirrorEpoch = 0;
                sample.selection = {};
                span = row;
                span.firstColumn = 0;
                found = true;
            }
            if (found) break;
        }
        CHECK(found && sample.target.pixels && sample.target.depth && sample.target.alpha);
        const bool complete = !gap && !marker;
        if (paint == Paint::Sea) sample.command.tint = SpriteRasterCommand::Tile_Material(9);
        if (mixed) {
            // Alternate wet and dry texels in the very same TMP span.
            CHECK(span.pixelCount <= 64);
            sample.command.tint = SpriteRasterCommand::Tile_Material(10, TileWaterMask::Mixed);
            span.Bind_Water(maskBit);
            if (extra) span.rleOffset = cliff;
            if (marker) sample.command.voxelY = SpriteRasterCommand::MaterializedLight;
        }
        CHECK(sample.command.Water_Material() == (paint != Paint::Dry) && sample.command.Light_Only() == marker);
        auto area = Bounds(sample.command);
        const auto baseline = batch.pending.size(), rows = batch.rows.size(), words = batch.bytes.size();
        const auto tables = batch.tables.size();
        const auto originalRows = batch.rows;
        const auto originalBytes = batch.bytes;
        auto expected = initial;
        if (marker || extra) {
            // Metadata and transparent extra texels leave the original color.
            const auto& c = sample.command;
            const auto cliffColor = batch.tables[c.paletteOffset + (1u | batch.tables[c.shadeOffset + 127])];
            for (int col = 0; col < area.Width; ++col) {
                auto& pixel = expected[std::size_t(area.Y) * Width + area.X + col];
                if (marker || (gap && col == 1)) pixel |= 0xffff0000u;
                else pixel = (pixel & 0xffff0000u) | cliffColor;
            }
        } else if (gap) {
            --span.pixelCount;
            --span.rleSize;
            const auto last = std::size_t(area.Y) * Width + area.X + area.Width - 1;
            expected[last] = 0xffff0000u | (expected[last] & 0xffffu);
        }
        bool folded{};
        for (unsigned frame = 0; frame != Frames; ++frame) {
            CHECK(!Begin_Terrain_Frame(View, false) && batch.reusingTerrain);
            if (pan && (frame == 128 || frame == 129)) {
                // Cross the reclamation threshold during a real exchange of
                // the two surfaces and both physical Z/A ring origins.
                const int dx = frame == 128 ? 1 : -1;
                const Point2D offset(dx, 0);
                Set_Scene_Pan(dx, 0);
                const auto src = Intersect(View, View - offset);
                CHECK(Pan_Terrain_Frame(src + offset, src));
                DepthBuffer->Pan(-dx, 0, 0xffff);
                AlphaBuffer->Pan(-dx, 0, 127);
                auto* previous = CompositeSurface;
                CompositeSurface = static_cast<DSurface*>(TileSurface);
                TileSurface = previous;
                CHECK(batch.terrain.retainedCommands == batch.pending.size() && !batch.pending.empty());
                sample = batch.pending.back();
                area += offset;
                CHECK(Bounds(sample.command) == area && sample.target.surface == TileSurface);
            } else Set_Scene_Pan(0, 0);
            LogicalSurface = TileSurface;
            // The newest suffix starts with the actual clear capture, followed
            // immediately by a TMP or a marker with the original palette.
            CHECK(Try_Queue_Depth_Clear(area));
            // Cross an old overhang when the next repaint fully replaces it.
            sample.command.mode = extra || (paint == Paint::Shore && frame == 127)
                ? SceneRasterMode::TerrainExtraDepth : SceneRasterMode::TerrainDepth;
            sample.command.firstRow = unsigned(batch.rows.size());
            batch.rows.push_back(span);
            batch.Queue(PendingDraw(sample));
            const auto before = batch.pending.size();
            const auto rowCount = batch.rows.size(), wordCount = batch.bytes.size();
            CHECK(blit());
            if (pan && frame == 128) CHECK((batch.pending.size() < before) == complete);
            folded |= batch.pending.size() < before;
            CHECK(batch.rows.size() == rowCount && batch.bytes.size() == wordCount && batch.tables.size() == tables);
            if (!complete) CHECK(batch.pending.size() == baseline + 2 * (frame + 1));
        }
        CHECK(batch.rows.size() == rows + 2 * Frames && batch.bytes.size() == words);
        CHECK(!std::memcmp(batch.rows.data(), originalRows.data(), rows * sizeof(SpriteRasterRow)));
        CHECK(batch.bytes == originalBytes);
        const SpriteRasterRow empty{0, 0, SpriteRasterRow::FlatDepth};
        for (unsigned frame = 0; frame != Frames; ++frame) {
            CHECK(!std::memcmp(&batch.rows[rows + 2 * frame], &empty, sizeof(empty)));
            CHECK(!std::memcmp(&batch.rows[rows + 2 * frame + 1], &span, sizeof(span)));
        }
        if (!complete) CHECK(!folded && batch.pending.size() > baseline + 256);
        else CHECK(folded && batch.pending.size() < baseline + 256);
        CHECK(publish(expected));
        Pixels replayed;
        CHECK(Read_Composite(replayed) && replayed == expected);
    }
    std::puts("PASS retained repaint: dry, sea and mixed TMP spans reclaim complete clears at rest and during ring pans; gaps and material-only markers preserve old color.");
    return true;
};
