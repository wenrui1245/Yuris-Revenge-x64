// SPDX-License-Identifier: GPL-3.0-or-later
int CheckRipple(Device& owner)
{
    Dx11SpriteRaster raster;
    constexpr int left = 115, top = 9, w = 41, h = 21, z = 310;
    Scene base(177, top + h + 10, 0x1234);
    base.command.mode = SceneRasterMode::Ripple;
    std::fill(base.depth.begin(), base.depth.end(), 0xffff);
    for (int y = 0; y < h; ++y) {
        auto* edge = base.depth.data() + (top + y) * base.width + left + 7;
        edge[0] = z - y - 1;
        edge[1] = z - y;
        edge[2] = z - y + 1;
    }
    auto expected = base;
    auto replay = base.color, copy = base.color;
    std::vector<SpriteRasterCommand> commands;
    std::vector<SpriteRasterRow> spans(1);
    std::vector<unsigned> words{0xdeadbeefu};
    const auto solid = [&](int y, unsigned short color) {
        commands.push_back({124, y, 23, 2, 0, 0, 0, 0, color, SceneRasterMode::Solid, 0});
        for (auto* plane : {&expected.color, &replay, &copy}) {
            for (int row = y; row < y + 2; ++row)
                std::fill_n(plane->data() + row * base.stride + 124, 23, color);
        }
    };
    const auto ripple = [&](int sx, int sy, unsigned qw, unsigned qh, unsigned pad, int extra, int depthZ) {
        const unsigned start = static_cast<unsigned>(words.size());
        words.resize(start + (qw * qh + 3) / 4);
        auto* quadrant = reinterpret_cast<unsigned char*>(words.data() + start);
        // Rebuild the original 512x256 signed displacement surface as One_Time did.
        // Layers 6 and 7 overflow a signed char. Unassigned cells stay at -1.
        std::vector<signed char> original(512 * 256, -1);
        auto* center = original.data() + 128 * 512 + 256;
        constexpr signed char indices[]{4, 15, 34, 61, 96, -117, -66, -1, 0, 127};
        for (int y = 0; y < int(qh); ++y) {
            for (int x = 0; x < int(qw); ++x) {
                const auto value = indices[(x + 7 * y) % std::size(indices)];
                quadrant[y * qw + x] = static_cast<unsigned char>(value);
                center[y * 512 + x] = center[y * 512 - x] = value;
                center[-y * 512 + x] = center[-y * 512 - x] = value;
            }
        }
        commands.push_back({left, top, w + int(pad), h + extra, static_cast<unsigned>(spans.size()),
            start * 4, qw | (qh << 16), depthZ, unsigned(sx | (sy << 16)), SceneRasterMode::Ripple, 0});
        spans.push_back({0, 0, 0, 0, h, pad, w});
        const auto depth = [&](int x, int y) { return base.depth[(top + y) * base.width + left + x]; };
        const unsigned origin = top * base.stride + left;
        Replay_Scene_Effect(commands.back(), spans, words, replay.data() + origin, int(base.stride), depth,
            copy.data() + origin, int(base.stride));

        // Point_To_Spiral_Index(0,layer) advances by 8*i per previous ring.
        // The original LUT added a byte stride to a 16-bit pointer for each layer.
        int sampleRows[128]{};
        for (int layer = 1; layer <= 5; ++layer)
            sampleRows[1 + 4 * layer * (layer - 1) + 3 * layer] = 2 * layer;
        const auto before = expected.color;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const int index = original[(sy + y) * 512 + sx + x];
                if (index <= 0 || depth(x, y) <= static_cast<unsigned short>(depthZ - y)) continue;
                const int delta = sampleRows[index];
                if (!delta || y + delta >= h + extra) continue;
                const unsigned dest = origin + y * base.stride + pad + x;
                expected.color[dest] = before[dest + delta * base.stride];
            }
        }
    };
    const auto input = [&] {
        auto frame = base.Native({1});
        frame.commands = commands;
        frame.rows = spans;
        frame.bytes = words;
        return frame;
    };
    const auto check = [&](const char* stage, std::initializer_list<unsigned> expectedUploads = {}) {
        if (expected.color != replay || expected.color != copy)
            return Fail(stage, "replay or copy differs from mirrored spiral reference");
        return CheckRender(raster, owner, expected, input(), expectedUploads, stage);
    };

    solid(top + h + 8, 0xc03f);
    ripple(236, 118, 21, 11, 5, 10, z);
    auto invalid = input();
    invalid.bytes = invalid.bytes.first(words.size() - 1);
    allocationCount = uploadCount = 0;
    if (raster.Render(*owner.device.Get(), *owner.context.Get(), invalid) || allocationCount || uploadCount)
        return Fail("ripple", "accepted truncated quadrant or touched planes");
    invalid = input();
    invalid.rows = invalid.rows.first(1);
    if (raster.Render(*owner.device.Get(), *owner.context.Get(), invalid) || allocationCount || uploadCount)
        return Fail("ripple", "accepted missing row or touched planes");
    --commands.back().tint;
    if (raster.Render(*owner.device.Get(), *owner.context.Get(), input()) || allocationCount || uploadCount)
        return Fail("ripple", "accepted source outside mirrored quadrant");
    ++commands.back().tint;
    const auto full = base.PlaneBytes();
    if (check("ripple retry, mirrored axes and shifted Z", {full, full, full})) return 1;

    solid(top + 13, 0xe61c);
    ripple(1, 1, 256, 128, 0, 0, z);
    ripple(512 - w, 256 - h, 256, 128, 3, 4, z);
    solid(top + 1, 0x1525);
    if (check("overlapping ripples, clipped source corners and short sampling tail")) return 1;
    ripple(236, 118, 21, 11, 5, 10, 8);
    return check("ripple unsigned depth wrap");
}
