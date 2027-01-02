// SPDX-License-Identifier: GPL-3.0-or-later
// Included inside Fixture::Check_Retained. Exercise actual publication and
// both consumers, including an omitted submit and a fresh device.
const auto checkSpriteArt = [&]() -> bool {
    constexpr int count = 12, top = Top + 4;
    std::array<unsigned char, count * 5> encoded{};
    for (int i = 0; i < count; ++i) {
        encoded[i * 5] = 5;
        encoded[i * 5 + 2] = 1;
        encoded[i * 5 + 3] = encoded[i * 5 + 4] = 2;
    }
    unsigned short light[256]{}, colors[256]{};
    colors[2] = 0x001f;
    colors[3] = 0xffe0;
    batch.frameActive = false;
    Clear_Batch();
    published.commands.clear();
    Tactical::DirtyAreas.Clear();
    camera(0, 0);
    CHECK(reset(0));
    batch.frameActive = true;
    CHECK(Begin_Terrain_Frame(View, true));
    LogicalSurface = TileSurface;
    tactical.Render_Tiles(RECT_NONE, RECT_NONE, true);
    CHECK(blit());
    const auto history = batch.terrain.Prefix();
    CHECK(history.id);

    Pixels expected = initial;
    const auto sprite = [&](int x, int z, int skip, unsigned short ink, bool valid = true) -> bool {
        SpriteBatchScope sprites(CompositeSurface);
        SpriteCaptureGuard capture(*CompositeSurface, true);
        CHECK(capture);
        SpriteLockScope lock(CompositeSurface);
        auto* pixels = static_cast<unsigned short*>(CompositeSurface->Lock({x, top}));
        CHECK(pixels);
        colors[1] = ink;
        SpriteDraw draw{};
        draw.target = {CompositeSurface, pixels,
            reinterpret_cast<unsigned short*>(DepthBuffer->Get_Buffer_Offset({x, top - Top})),
            reinterpret_cast<unsigned short*>(AlphaBuffer->Get_Buffer_Offset({x, top - Top}))};
        draw.input = {encoded.data(), nullptr, light, colors};
        auto& v = draw.view;
        v.x = x;
        v.y = top;
        v.width = 3 - skip;
        v.height = count;
        v.leadSkip = skip;
        v.pitch = CompositeSurface->Stride();
        v.depthStride = DepthBuffer->Get_Bounds().Width;
        v.alphaStride = AlphaBuffer->Get_Bounds().Width;
        v.paletteSize = 256;
        v.depth = {z, 0, 1, 3, 1};
        v.depthWrite = true;
        v.mode = SceneRasterMode::LitSprite;
        const bool ok = Try_Queue_Sprite(draw);
        CHECK(CompositeSurface->Unlock() && ok == valid);
        if (ok) {
            for (int i = 0; i < count; ++i) {
                for (int j = 0; j < v.width; ++j) {
                    auto& pixel = expected[(top + i) * Width + x + j];
                    CHECK((pixel >> 16) > unsigned(z + i / 3));
                    pixel = (unsigned(z + i / 3) << 16) | colors[encoded[i * 5 + 2 + skip + j]];
                }
            }
        }
        return true;
    };

    CHECK(sprite(3, 6, 0, 0xf800) && publish(expected));
    CHECK(!Begin_Terrain_Frame(View, false) && blit());
    CHECK(batch.rows.size() == history.rows && batch.bytes.size() == history.words);
    expected = initial;
    const auto series = [&]() -> bool {
        CHECK(sprite(3, 6, 0, 0xf800));
        const auto first = batch.pending.back().command.firstRow;
        const auto bytes = batch.bytes.size(), rows = batch.rows.size();
        CHECK(sprite(12, 6, 0, 0x07e0));
        CHECK(batch.pending.back().command.firstRow == first && batch.rows.size() == rows);
        CHECK(sprite(21, 16, 1, 0xf800));
        const auto second = batch.pending.back().command.firstRow;
        CHECK(second != first && batch.rows[second].baseZ == 16 && batch.rows[second + 3].baseZ == 17);
        CHECK(batch.rows[second].leadSkip == 1 && batch.rows[first].leadSkip == 0);
        CHECK(batch.rows[second].rleOffset == batch.rows[first].rleOffset && batch.bytes.size() == bytes);
        CHECK(sprite(24, 6, 1, 0x07e0));
        const auto clipped = batch.pending.back().command.firstRow;
        CHECK(clipped != first && batch.rows[clipped].leadSkip == 1);
        CHECK(sprite(26, 6, 0, 0xf800));
        CHECK(batch.pending.back().command.firstRow == first && batch.bytes.size() == bytes);
        return true;
    };
    CHECK(series() && publish(expected));
    const auto rows = batch.rows.size(), words = batch.bytes.size();
    CHECK(rows == history.rows + 3 * count && words > history.words);
    CHECK(published.prefix.id == history.id && published.prefix.rows == history.rows);
    for (int tick = 0; tick < 3; ++tick) {
        CHECK(!Begin_Terrain_Frame(View, false) && blit());
        expected = initial;
        CHECK(series());
        CHECK(batch.rows.size() == rows && batch.bytes.size() == words);
        if (tick == 0) continue;
        CHECK(publish(expected));
        CHECK(published.prefix.id == history.id && published.prefix.rows == rows && published.prefix.words == words);
    }
    // The pointer still matches. A malformed last header must roll back;
    // a different final pixel must create a distinct immutable payload.
    const auto pending = batch.pending.size();
    encoded[encoded.size() - 5] = 2;
    CHECK(sprite(29, 6, 0, 0xf800, false));
    CHECK(batch.rows.size() == rows && batch.bytes.size() == words && batch.pending.size() == pending);
    encoded[encoded.size() - 5] = 5;
    encoded.back() = 3;
    CHECK(sprite(29, 6, 0, 0xf800) && batch.rows.size() == rows + count && batch.bytes.size() > words);
    CHECK(sprite(38, 6, 0, 0x07e0) && batch.rows.size() == rows + count);
    CHECK(publish(expected));
    Dx11SpriteRaster empty;
    CHECK(Compare_GPU(empty, device, context, expected));
    CHECK(!Begin_Terrain_Frame(View, false) && blit());
    CHECK(batch.rows.size() == rows && batch.bytes.size() == words);
    expected = initial;
    CHECK(sprite(41, 6, 0, 0xf800));
    CHECK(batch.rows.size() == rows + count && batch.bytes.size() > words);
    CHECK(publish(expected));
    Pixels resolved;
    CHECK(Read_Composite(resolved) && resolved == expected);
    batch.frameActive = false;
    Clear_Batch();
    published.commands.clear();
    CHECK(reset(0));
    camera(0, 0);
    batch.frameActive = true;
    LogicalSurface = TileSurface;
    std::puts("PASS SHP residency: shared art, independent clips, depths, palettes, skipped submit, changed bytes, CPU replay and device recreation.");
    return true;
};
CHECK(checkSpriteArt());
