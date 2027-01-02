// SPDX-License-Identifier: GPL-3.0-or-later
// Include beside checkDepthClear inside Fixture::Check_Retained. Reuse the
// real retained TMPs, circular Z/A planes, native queue and shipping raster.
const auto checkDiamondClear = [&]() -> bool {
    struct DiamondCase { Point2D origin; Rect clip; bool empty; };
    for (const auto& test : {
            DiamondCase{{16, 20}, View, false},
            DiamondCase{{-12, Top - 6}, View, false},
            DiamondCase{{Width - 25, Height - 10}, View, false},
            DiamondCase{{16, 20}, {35, 24, 12, 9}, false},
            DiamondCase{{16, 20}, {16, 20, 3, 2}, true}}) {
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
        CHECK(!Begin_Terrain_Frame(View, false) && batch.reusingTerrain && !batch.pending.empty());
        LogicalSurface = TileSurface;

        std::array<unsigned char, Width * Height> indices;
        indices.fill(1);
        unsigned short light[256]{}, palette[256]{};
        const auto probe = [&](const Rect& area, int z, unsigned short ink) -> bool {
            SpriteBatchScope sprites(TileSurface);
            SpriteCaptureGuard capture(*TileSurface, true);
            CHECK(capture);
            SpriteLockScope lock(TileSurface);
            auto* pixels = static_cast<unsigned short*>(TileSurface->Lock(area.Top_Left()));
            CHECK(pixels);
            palette[1] = ink;
            SpriteDraw draw{};
            draw.target = {TileSurface, pixels,
                reinterpret_cast<unsigned short*>(DepthBuffer->Get_Buffer_Offset({area.X, area.Y - Top})),
                reinterpret_cast<unsigned short*>(AlphaBuffer->Get_Buffer_Offset({area.X, area.Y - Top}))};
            draw.input = {indices.data(), nullptr, light, palette};
            draw.view.x = area.X;
            draw.view.y = area.Y;
            draw.view.width = draw.view.indexStride = area.Width;
            draw.view.height = area.Height;
            draw.view.pitch = TileSurface->Stride();
            draw.view.depthStride = DepthBuffer->Get_Bounds().Width;
            draw.view.alphaStride = AlphaBuffer->Get_Bounds().Width;
            draw.view.paletteSize = 256;
            draw.view.depth.z = z;
            draw.view.depthWrite = true;
            draw.view.mode = SceneRasterMode::IndexedSprite;
            const bool queued = Try_Queue_Sprite(draw);
            CHECK(TileSurface->Unlock() && queued);
            return true;
        };
        // Near red across the viewport makes every tip, bounding-box corner
        // and clipped outer edge observable; untouched sentinel Z cannot hide
        // an accidental rectangular clear. Only one later sample turns blue.
        CHECK(probe(View, 0, 0xf800));
        const auto diamond = Prepare_Terrain_Diamond(test.origin.X, test.origin.Y,
            {test.clip.X, test.clip.Y, test.clip.Width, test.clip.Height});
        std::vector<SpriteRasterCommand> prefix;
        for (const auto& pending : batch.pending) prefix.push_back(pending.command);
        const auto rowCount = batch.rows.size(), wordCount = batch.bytes.size();
        if (test.clip == View) {
            CHECK(TileDrawers.Count() == 0 && TileDrawers.Add(cell.Drawer));
            cell.Wipe_Depth(test.origin, test.clip);
            TileDrawers.Delete(cell.Drawer);
        } else CHECK(Try_Queue_Depth_Clear(diamond));
        CHECK(batch.pending.size() == prefix.size() + (test.empty ? 0u : 1u));
        for (std::size_t i = 0; i < prefix.size(); ++i)
            CHECK(!std::memcmp(&batch.pending[i].command, &prefix[i], sizeof(SpriteRasterCommand)));
        CHECK(batch.bytes.size() == wordCount);
        if (test.empty) CHECK(batch.rows.size() == rowCount);
        else {
            const auto& pending = batch.pending.back();
            const auto& clear = pending.command;
            CHECK(clear.mode == SceneRasterMode::DepthClear && clear.tint == 1 &&
                Bounds(clear) == Rect(diamond.bounds.x, diamond.bounds.y, diamond.bounds.width, diamond.bounds.height));
            CHECK(pending.target.surface == TileSurface && pending.target.depth && !pending.target.alpha);
        }

        auto expected = initial;
        Point2D farProbe(-1, -1);
        unsigned covered = 0, untouched = 0;
        // Independent geometric oracle: do not read the command's rows or
        // Prepare_Terrain_Diamond's spans when deciding which Z may change.
        for (int y = View.Y; y < View.Y + View.Height; ++y) {
            for (int x = View.X; x < View.X + View.Width; ++x) {
                const int row = y - test.origin.Y;
                const int span = row >= 0 && row < TerrainDiamondRows
                    ? 4 * (std::min)(row + 1, TerrainDiamondRows - row) : 0;
                const int left = test.origin.X + (TerrainDiamondWidth - span) / 2;
                const bool hit = span && test.clip.Is_Point_Within({x, y}) && x >= left && x < left + span;
                expected[y * Width + x] = (hit ? 0xffff0000u : 0u) | 0xf800u;
                if (hit) {
                    ++covered;
                    if (farProbe.X < 0) farProbe = {x, y};
                } else ++untouched;
            }
        }
        CHECK((covered == 0) == test.empty && untouched > 0);
        if (!test.empty) {
            CHECK(probe({farProbe.X, farProbe.Y, 1, 1}, 60000, 0x001f));
            expected[farProbe.Y * Width + farProbe.X] = (60000u << 16) | 0x001fu;
        }
        CHECK(blit() && publish(expected)); // GPU: compare every RGB565/Z pixel.
        Pixels replayed;
        CHECK(Read_Composite(replayed) && replayed == expected);
        for (const auto& pending : batch.pending) CHECK(pending.command.mode != SceneRasterMode::DepthClear);
        CHECK(Read_Composite(replayed) && replayed == expected);
        CHECK(*reinterpret_cast<const unsigned short*>(AlphaBuffer->Get_Buffer_Offset({0, 0})) == 127);
    }
    batch.frameActive = false;
    Clear_Batch();
    published.commands.clear();
    Tactical::DirtyAreas.Clear();
    CHECK(reset(0));
    camera(0, 0);
    batch.frameActive = true;
    LogicalSurface = TileSurface;
    std::puts("PASS diamond depth clear: one sparse command, clipped tips and corners, near-Z preservation, GPU/CPU ordering and empty corner.");
    return true;
};
