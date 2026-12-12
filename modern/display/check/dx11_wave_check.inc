// SPDX-License-Identifier: GPL-3.0-or-later
int CheckWave(Device& owner)
{
    Dx11SpriteRaster raster;
    constexpr int left = 119, top = 9, w = 53, h = 27, z = 310;
    Scene base(183, 41, 0);
    base.command.mode = SceneRasterMode::Wave; // CheckPixels should compare the complete reference scene.
    for (unsigned i = 0; i < base.depth.size(); ++i) {
        base.color[i / base.width * base.stride + i % base.width] = static_cast<unsigned short>(i * 19937u);
        base.depth[i] = 0xffff;
    }
    std::array<SpriteRasterRow, h + 1> spans{}; // Row zero belongs to the interleaved solids.
    for (int y = 3; y < h - 3; ++y) {
        spans[1 + y].firstColumn = 3 + y % 3;
        spans[1 + y].pixelCount = w - spans[1 + y].firstColumn - 3 - y % 4;
        auto* edge = base.depth.data() + (top + y) * base.width + 127;
        edge[0] = z - y - 1;
        edge[1] = z - y;
        edge[2] = z - y + 1;
    }
    std::array<short, WaveRadii> sine{};
    for (unsigned i = 0; i < sine.size(); ++i)
        sine[i] = static_cast<short>(int((i * 7 + 19) % 25) - 12);

    auto expected = base;
    auto replay = base.color;
    std::vector<SpriteRasterCommand> commands;
    std::vector<unsigned> words;
    const auto reset = [&] {
        expected = base;
        replay = base.color;
        commands.clear();
        words.assign(1, 0xdeadbeefu); // Exercise byte offsets even for the first wave.
    };
    const auto solid = [&](int x, unsigned short color) {
        commands.push_back({x, 16, 9, 11, 0, 0, 0, 0, color, SceneRasterMode::Solid, 0});
        for (int y = 16; y < 27; ++y) {
            std::fill_n(expected.color.data() + y * base.stride + x, 9, color);
            std::fill_n(replay.data() + y * base.stride + x, 9, color);
        }
    };
    const auto wave = [&](unsigned type, WaveParameters p, bool custom = false) {
        const unsigned start = static_cast<unsigned>(words.size());
        const auto samples = p.strength < 0 ? sizeof(sine) : 0;
        words.resize(start + (sizeof(p) + samples + 3) / 4);
        std::memcpy(words.data() + start, &p, sizeof(p));
        if (samples) std::memcpy(words.data() + start + sizeof(p) / 4, sine.data(), samples);
        commands.push_back({left, top, w, h, 1, 4 * start, 0, z, type, SceneRasterMode::Wave, 0});
        const auto depth = [&](int x, int y) { return base.depth[(top + y) * base.width + left + x]; };
        Replay_Scene_Effect(commands.back(), spans, words, replay.data() + top * base.stride + left,
            int(base.stride), depth);

        // Independent wave.cpp offset table and pixel operations. Freeze the source of
        // each command so the expected result is independent of either traversal order.
        constexpr int steps[]{0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 3, 3, 3};
        const auto before = expected.color;
        for (int y = 3; y < h - 3; ++y) {
            for (int x = 3 + y % 3; x < w - 3 - y % 4; ++x) {
                if (depth(x, y) <= z - y) continue;
                int mult = p.strength, step = 0;
                if (type == 0 || type == 3) {
                    const int u = std::abs(x - p.originX), v = std::abs(y - p.originY);
                    if (u >= 300 || v >= 300) continue;
                    // fastmath::sqrtf uses 13 mantissa bits in addition to the leading one.
                    const unsigned square = u * u + v * v;
                    const int shift = (std::max)(0, int(std::bit_width(square)) - 14);
                    const int radius = int(std::sqrt(double((square >> shift) << shift)));
                    const int a = (std::min)(std::abs(int(sine[radius])), type == 3 ? 9 : 12);
                    step = steps[a];
                    mult = 110 + 8 * a;
                }
                const int dest = (top + y) * int(base.stride) + left + x;
                const auto old = before[dest + step * (p.dx + p.dy * int(base.stride))];
                int r = (old >> 11) * 8, g = ((old >> 5) & 63) * 4, b = (old & 31) * 8;
                if (custom) {
                    const auto tint = [&](int channel, int value) {
                        const auto delta = (256LL * p.add[channel] + 1LL * value * p.scale[channel]) * mult;
                        return int(std::clamp(value + (delta >> 16), 0LL, 255LL));
                    };
                    r = tint(0, r);
                    g = tint(1, g);
                    b = tint(2, b);
                } else if (type == 0) {
                    g += g * mult >> 8;
                    b += b * mult >> 8;
                } else if (type == 3) {
                    r += r * (mult / 2) >> 8;
                    b += b * mult * 4 >> 8;
                } else {
                    r += mult * 64 >> 8;
                    b += mult * 96 >> 8;
                }
                expected.color[dest] = static_cast<unsigned short>(((std::min)(r, 255) >> 3) << 11
                    | ((std::min)(g, 255) >> 2) << 5 | ((std::min)(b, 255) >> 3));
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
    const auto check = [&](const char* stage, std::initializer_list<unsigned> uploadsExpected = {}) {
        if (expected.color != replay) return Fail(stage, "CPU replay differs from wave.cpp reference");
        return CheckRender(raster, owner, expected, input(), uploadsExpected, stage);
    };

    reset();
    wave(0, {-296, -296, 1, 1, {}, {0, 256, 256}, -1}); // (299,299) uses the final short.
    auto invalid = input();
    invalid.bytes = invalid.bytes.first(words.size() - 1);
    allocationCount = uploadCount = 0;
    if (raster.Render(*owner.device.Get(), *owner.context.Get(), invalid) || allocationCount || uploadCount)
        return Fail("wave", "accepted truncated sine data or touched planes");
    invalid = input();
    invalid.rows = invalid.rows.first(h);
    if (raster.Render(*owner.device.Get(), *owner.context.Get(), invalid) || allocationCount || uploadCount)
        return Fail("wave", "accepted truncated spans or touched planes");
    allocationLimit = 1;
    const auto failed = raster.Render(*owner.device.Get(), *owner.context.Get(), input());
    allocationLimit = 3;
    if (failed || allocationCount != 2 || uploadCount) return Fail("wave", "expected partial allocation failure");
    const auto full = base.PlaneBytes();
    if (check("wave retry at last radius", {full, full, full})) return 1;

    constexpr int directions[][2]{{0,-1}, {1,-1}, {1,0}, {1,1}, {0,1}, {-1,1}, {-1,0}, {-1,-1}};
    for (const auto& d : directions) {
        reset();
        wave(0, {21, 10, d[0], d[1], {}, {0, 256, 256}, -1});
        if (check("sonic across bins")) return 1;
        solid(140, 0x1234);
        wave(3, {11, 15, -d[0], -d[1], {}, {128, 0, 1024}, -1});
        wave(1, {0, 0, 0, 0, {64, 0, 96}, {}, 160});
        solid(156, 0xa13c);
        wave(2, {0, 0, 0, 0, {64, 0, 96}, {}, 34});
        solid(125, 0x315f);
        if (check("ordered sonic, magnetic, laser, big laser and solids")) return 1;
    }
    reset();
    solid(140, 0x8410); // All three channels decode to 128, cancelling the large signed terms.
    wave(2, {0, 0, 0, 0, {1073741823, -1073741823, 2147483647},
        {-2147483647 - 1, 2147483647, -2147483647 - 1}, 255}, true);
    invalid = input();
    invalid.bytes = invalid.bytes.first(words.size() - 1);
    if (raster.Render(*owner.device.Get(), *owner.context.Get(), invalid))
        return Fail("laser", "accepted truncated parameters");
    return check("laser retry with extreme signed Tint");
}
