// SPDX-License-Identifier: GPL-3.0-or-later
// Start with the visible half of a real TMP. After the surface exchange,
// complete the diamond from the new strip, checking both consumers.
const auto checkSeam = [&]() -> bool {
    std::array<unsigned char, TerrainDiamondBytes> art{}, z{};
    for (unsigned i = 0; i < art.size(); ++i) {
        art[i] = 1 + i % 2;
        z[i] = i % 37;
    }
    const unsigned short colors[256]{0, 0x1234, 0x5678};
    const unsigned short other[256]{0, 0x00ff, 0xffff};
    const unsigned short light[256]{};
    enum class Case { Adjacent, OtherDepth, Overlap, Gap, Relocated, Replaced, FullBank };
    for (auto delta : {Point2D(21, 0), Point2D(-21, 0), Point2D(0, 12), Point2D(0, -12)}) {
        const int x = delta.X > 0 ? 0 : delta.X < 0 ? Width - TerrainDiamondWidth : 18;
        const int y = delta.Y > 0 ? Top : delta.Y < 0 ? Height - TerrainDiamondRows : Top + 10;
        const auto src = Intersect(View, View - delta);
        const auto dest = src + delta;
        Rect strip = View;
        if (delta.X) {
            strip.Width -= dest.Width;
            if (delta.X < 0) strip.X += dest.Width;
        } else {
            strip.Height -= dest.Height;
            if (delta.Y < 0) strip.Y += dest.Height;
        }
        for (auto test : {Case::Adjacent, Case::OtherDepth, Case::Overlap, Case::Gap,
                Case::Relocated, Case::Replaced, Case::FullBank}) {
            if (!delta.X && test >= Case::Gap) continue;
            batch.frameActive = false;
            Clear_Batch();
            published.commands.clear();
            CHECK(reset(0));
            batch.frameActive = true;
            CHECK(Begin_Terrain_Frame(View, true));
            Pixels expected;
            expected.fill(0xffff0000u | Background);
            auto live = art;
            const auto piece = [&](int px, int py, const Rect& clip, int base, const unsigned short* palette) -> bool {
                LogicalSurface = TileSurface;
                TerrainBatchScope terrain(TileSurface);
                TerrainCaptureGuard capture(*TileSurface, true);
                auto shape = Prepare_Terrain_Diamond(px, py, {clip.X, clip.Y, clip.Width, clip.Height});
                const auto& r = shape.bounds;
                if (test == Case::Gap && clip == strip) {
                    auto& center = shape.rows[14];
                    CHECK(center.pixelCount);
                    --center.pixelCount;
                    if (delta.X < 0) {
                        ++center.firstColumn;
                        ++center.sourceOffset;
                    }
                }
                auto* pixels = static_cast<unsigned short*>(TileSurface->Lock({r.x, r.y}));
                CHECK(capture && pixels);
                const Point2D pos(r.x, r.y - Top);
                TerrainDraw draw{TileSurface, pixels, TileSurface->Stride(), live.data(), z.data(),
                    reinterpret_cast<unsigned short*>(DepthBuffer->Get_Buffer_Offset(pos)), Width,
                    reinterpret_cast<unsigned short*>(Shroud_Offset(*AlphaBuffer, pos, r.width, r.height, true)),
                    Width, base, light, palette, 256};
                CHECK(Try_Queue_Terrain(draw, shape) && TileSurface->Unlock());
                for (int i = 0; i < r.height; ++i) {
                    const auto& row = shape.rows[i];
                    for (unsigned j = 0; j < row.pixelCount; ++j) {
                        const auto at = row.sourceOffset + j;
                        expected[(y + r.y - py + i) * Width + x + r.x - px + row.firstColumn + j] =
                            (unsigned(base + z[at]) << 16) | palette[live[at]];
                    }
                }
                return true;
            };
            CHECK(piece(x - delta.X, y - delta.Y, View, 120, colors));
            if (test == Case::Relocated) {
                const auto bank = batch.bytes;
                batch.bytes.insert(batch.bytes.end(), bank.begin(), bank.end());
                const auto move = unsigned(bank.size() * sizeof(unsigned));
                for (auto& row : batch.rows) {
                    row.rleOffset += move;
                    row.depthOffset += move;
                }
            }
            CHECK(blit());
            const auto oldId = batch.terrain.id;
            const auto original = batch.rows;
            batch.Prepare_Pan(src, [] { return true; }, &dest);
            CHECK(!Begin_Terrain_Frame(View, false));
            Set_Scene_Pan(delta.X, delta.Y);
            CHECK(Pan_Terrain_Frame(dest, src));
            DepthBuffer->Pan(-delta.X, -delta.Y, 0xffff);
            AlphaBuffer->Pan(-delta.X, -delta.Y, 127);
            auto* previous = CompositeSurface;
            CompositeSurface = static_cast<DSurface*>(TileSurface);
            TileSurface = previous;
            if (test == Case::FullBank) {
                // One more clear just before the normal background pack.
                LogicalSurface = TileSurface;
                batch.rows.reserve(TerrainHistory::MaxPanRows);
                batch.rows.resize(TerrainHistory::MaxRows);
                CHECK(Try_Queue_Depth_Clear(Rect(45, Top + 52, 2, 1)));
                batch.rows.resize(TerrainHistory::MaxPanRows);
                CHECK(!Try_Queue_Depth_Clear(Rect(45, Top + 52, 2, 1)));
            }
            if (test == Case::Replaced) {
                // Same address, changed bytes under the *old* half.
                live[420 + (delta.X > 0 ? delta.X : 0)] ^= 3;
            }
            if (test == Case::Overlap) CHECK(piece(x, y, strip, 120, other));
            CHECK(piece(x, y, strip, test == Case::OtherDepth ? 201 : 120, colors));
            CHECK(batch.pending.size() == (test == Case::Adjacent || test == Case::Relocated ? 1 : test == Case::Overlap ? 3 : 2));
            CHECK(!std::memcmp(original.data(), batch.rows.data(), original.size() * sizeof(SpriteRasterRow)));
            CHECK(blit() && publish(expected));
            if (test == Case::FullBank) {
                CHECK(batch.terrain.id != oldId && batch.terrain.Prefix().Table_Stream() == oldId);
                CHECK(batch.rows.size() == TerrainDiamondRows + 1);
            }
            Pixels cpu;
            CHECK(Read_Composite(cpu) && cpu == expected);
        }
    }
    batch.frameActive = false;
    Clear_Batch();
    published.commands.clear();
    CHECK(reset(0));
    batch.frameActive = true;
    LogicalSurface = TileSurface;
    std::puts("PASS TMP seam: four directions, clipped tips, other depths, overlap, gaps, immutable rows and GPU/CPU replay.");
    return true;
};
CHECK(checkSeam());
