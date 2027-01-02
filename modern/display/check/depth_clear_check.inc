// SPDX-License-Identifier: GPL-3.0-or-later
// Included inside Fixture::Check_Retained. Use its real terrain, dirty queue,
// ring buffers, visible publication, shipping GPU raster and CPU readback.
#include "terrain_repaint_check.inc"
#include "diamond_clear_check.inc"

const auto checkDepthClear = [&]() -> bool {
    struct WipeCase { Rect area; Point2D delta; };
    for (const auto& test : {WipeCase{{43, 32 - Top, 10, 5}, {0, 0}},
            WipeCase{{-3, -2, 7, 5}, {2, 1}},
            WipeCase{{Width - 3, View.Height - 2, 8, 7}, {1, 1}}}) {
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

        const Rect local = Intersect(Rect(0, 0, View.Width, View.Height), test.area + test.delta);
        const Rect world = local + View.Top_Left();
        CHECK(local.Width >= 2 && local.Height >= 1);
        const Point2D at(world.X, world.Y);
        const auto first = std::size_t(at.Y) * Width + at.X;
        CHECK((initial[first] >> 16) > 0 && (initial[first + 1] >> 16) > 0);
        // Two native indexed samples write near Z and red first. Only the
        // left sample is redrawn at far Z after the wipe. Its neighbor must
        // keep its red color while receiving only the far-depth sentinel.
        const unsigned char indices[]{1, 1};
        unsigned short light[256]{}, palette[256]{};
        palette[1] = 0xf800;
        const auto sprite = [&](int width, int z, unsigned short color) -> bool {
            SpriteBatchScope sprites(TileSurface);
            SpriteCaptureGuard capture(*TileSurface, true);
            CHECK(capture);
            SpriteLockScope lock(TileSurface);
            auto* colorPixels = static_cast<unsigned short*>(TileSurface->Lock(at));
            CHECK(colorPixels);
            palette[1] = color;
            SpriteDraw draw{};
            draw.target = {TileSurface, colorPixels,
                reinterpret_cast<unsigned short*>(DepthBuffer->Get_Buffer_Offset({at.X, at.Y - Top})),
                reinterpret_cast<unsigned short*>(AlphaBuffer->Get_Buffer_Offset({at.X, at.Y - Top}))};
            draw.input = {indices, nullptr, light, palette};
            draw.view.x = at.X;
            draw.view.y = at.Y;
            draw.view.width = draw.view.indexStride = width;
            draw.view.height = 1;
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
        CHECK(sprite(2, 0, 0xf800));
        std::vector<SpriteRasterCommand> prefix;
        for (const auto& draw : batch.pending) prefix.push_back(draw.command);
        const auto rows = batch.rows.size(), words = batch.bytes.size();
        // Entirely clipped requests disappear without touching older TMPs.
        CHECK(Tactical::DirtyAreas.Add(DirtyAreaStruct(Rect(-20, -20, 2, 2), false)));
        tactical.Wipe_Depth(false, 0, 0, View);
        CHECK(!Tactical::DirtyAreas.Count() && batch.pending.size() == prefix.size());
        CHECK(Tactical::DirtyAreas.Add(DirtyAreaStruct(test.area, false)));
        tactical.Wipe_Depth(false, test.delta.X, test.delta.Y, View);
        CHECK(Tactical::DirtyAreas.Count() == 1 && Tactical::DirtyAreas[0].Area == local);
        CHECK(batch.pending.size() == prefix.size() + 1 && batch.rows.size() == rows + 1 && batch.bytes.size() == words);
        for (std::size_t i = 0; i < prefix.size(); ++i)
            CHECK(!std::memcmp(&batch.pending[i].command, &prefix[i], sizeof(SpriteRasterCommand)));
        const auto& clear = batch.pending.back().command;
        CHECK(clear.mode == SceneRasterMode::DepthClear && Bounds(clear) == world);
        CHECK(sprite(1, 60000, 0x001f));
        auto expected = initial;
        for (int y = world.Y; y < world.Y + world.Height; ++y)
            for (int x = world.X; x < world.X + world.Width; ++x)
                expected[y * Width + x] = 0xffff0000u | (initial[y * Width + x] & 0xffffu);
        expected[first] = (60000u << 16) | 0x001fu;
        expected[first + 1] = 0xffff0000u | 0xf800u;
        CHECK(blit() && publish(expected));
        Pixels replayed;
        CHECK(Read_Composite(replayed) && replayed == expected);
        CHECK(*reinterpret_cast<const unsigned short*>(AlphaBuffer->Get_Buffer_Offset({at.X, at.Y - Top})) == 127);
        // A CPU read must resolve every executable clear/probe dependency;
        // retained lighting metadata may remain, but no clear can run twice.
        for (const auto& draw : batch.pending) CHECK(draw.command.mode != SceneRasterMode::DepthClear);
        CHECK(Read_Composite(replayed) && replayed == expected);
        Tactical::DirtyAreas.Clear();
    }
    CHECK(checkDiamondClear() && checkTerrainRepaint());
    // The next real frame must not inherit a clear, stale target or dirty box.
    batch.frameActive = false;
    Clear_Batch();
    published.commands.clear();
    Tactical::DirtyAreas.Clear();
    CHECK(batch.pending.empty() && reset(0));
    camera(0, 0);
    batch.frameActive = true;
    LogicalSurface = TileSurface;
    std::puts("PASS dirty depth commands: TMP retention, Z-only color preservation, near/clear/far ordering, shifted edge clips, ring replay and cleanup.");
    return true;
};
