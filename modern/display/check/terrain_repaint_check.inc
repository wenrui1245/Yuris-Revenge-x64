// SPDX-License-Identifier: GPL-3.0-or-later
// Real retained-TMP fixture. Only command slots may be reclaimed; the row,
// byte and palette banks remain append-only through these small dirty frames.
const auto checkTerrainRepaint = [&]() -> bool {
    constexpr unsigned Frames = 144; // Two appended draws cross initial + 256.
    for (const bool gap : {false, true}) {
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
        const Rect area = Bounds(sample.command);
        const auto baseline = batch.pending.size(), rows = batch.rows.size(), words = batch.bytes.size();
        const auto tables = batch.tables.size();
        const auto originalRows = batch.rows;
        const auto originalBytes = batch.bytes;
        auto expected = initial;
        if (gap) {
            --span.pixelCount;
            --span.rleSize;
            const auto last = std::size_t(area.Y) * Width + area.X + area.Width - 1;
            expected[last] = 0xffff0000u | (expected[last] & 0xffffu);
        }
        bool folded{};
        for (unsigned frame = 0; frame != Frames; ++frame) {
            CHECK(!Begin_Terrain_Frame(View, false) && batch.reusingTerrain);
            LogicalSurface = TileSurface;
            // The newest suffix starts with the actual clear capture, followed
            // immediately by an opaque TMP with the original palette/bytes.
            CHECK(Try_Queue_Depth_Clear(area));
            sample.command.firstRow = unsigned(batch.rows.size());
            batch.rows.push_back(span);
            batch.Queue(PendingDraw(sample));
            const auto before = batch.pending.size();
            const auto rowCount = batch.rows.size(), wordCount = batch.bytes.size();
            CHECK(blit());
            folded |= batch.pending.size() < before;
            CHECK(batch.rows.size() == rowCount && batch.bytes.size() == wordCount && batch.tables.size() == tables);
            if (gap) CHECK(batch.pending.size() == baseline + 2 * (frame + 1));
        }
        CHECK(batch.rows.size() == rows + 2 * Frames && batch.bytes.size() == words);
        CHECK(!std::memcmp(batch.rows.data(), originalRows.data(), rows * sizeof(SpriteRasterRow)));
        CHECK(batch.bytes == originalBytes);
        const SpriteRasterRow empty{0, 0, SpriteRasterRow::FlatDepth};
        for (unsigned frame = 0; frame != Frames; ++frame) {
            CHECK(!std::memcmp(&batch.rows[rows + 2 * frame], &empty, sizeof(empty)));
            CHECK(!std::memcmp(&batch.rows[rows + 2 * frame + 1], &span, sizeof(span)));
        }
        if (gap) CHECK(!folded && batch.pending.size() > baseline + 256);
        else CHECK(folded && batch.pending.size() < baseline + 256);
        CHECK(publish(expected));
        Pixels replayed;
        CHECK(Read_Composite(replayed) && replayed == expected);
    }
    std::puts("PASS retained repaint: complete TMP spans reclaim repeated clear/tile commands without repacking; one-pixel gaps retain old commands and color.");
    return true;
};
