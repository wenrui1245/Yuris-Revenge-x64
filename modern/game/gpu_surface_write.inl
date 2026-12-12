// SPDX-License-Identifier: GPL-3.0-or-later
// Included beside the color-only primitives in gpu_sprite_batch.cpp.

static bool Can_Queue_Surface_Write(Surface& dest)
{
    // A copy scope transfers the backing pixels as well as forwarding the
    // original draws. A replay or an escaped Lock must see immediate stores.
    return !copyScope && !batch.capturingTerrain && Can_Queue_Primitive(&dest) &&
        Requires_Access(&dest) && !pixelBorrows.Exposed(&dest) &&
        typeid(dest) == typeid(DSurface) && !dest.Is_Direct_Draw();
}

static bool Can_Snapshot_Surface(Surface& dest, const Surface& source)
{
    // Pan swaps the tile and composite roles after copying their CPU bases.
    // Only native memory surfaces have the synchronous lock contract here.
    return &source != TileSurface && Can_Queue_Surface_Write(dest) &&
        (typeid(source) == typeid(DSurface) || typeid(source) == typeid(BSurface)) &&
        !source.Is_Direct_Draw() && source.Bytes_Per_Pixel() == 2;
}

// Step floor((skip+i)*src/dst) relative to the first clipped sample. Both
// remainders are below INT_MAX, so one unsigned addition suffices per step.
struct SurfaceSampleStep {
    unsigned whole, fraction, divisor, phase;

    SurfaceSampleStep(unsigned src, unsigned dst, unsigned skip)
        : whole(src / dst), fraction(src % dst), divisor(dst),
          phase(unsigned(std::uint64_t(skip) * src % dst)) {}

    bool Fits(unsigned count, unsigned samples) const
    {
        const std::uint64_t steps = count - 1;
        return whole * steps + (phase + fraction * steps) / divisor + 1 == samples;
    }

    unsigned Advance()
    {
        phase += fraction;
        const unsigned carry = phase >= divisor;
        if (carry) phase -= divisor;
        return whole + carry;
    }
};

struct SurfaceScale {
    SurfaceSampleStep x, y;
};

static bool Append_Scaled_Rows(const HudShapeDraw& draw, SurfaceScale scale)
{
    // HudImage addresses one packed RGB565 row per output line. Repeated
    // lines share the same bytes on the GPU and in software replay. Only
    // horizontal resampling requires packing individual source samples.
    const unsigned size = 2u * draw.dest.Width;
    const auto* src = draw.pixels;
    unsigned offset = 0;
    for (int y = 0; y < draw.dest.Height; ++y) {
        const unsigned rows = y ? scale.y.Advance() : 0;
        if (!y || rows) {
            src += std::size_t(rows) * draw.sourceStride;
            if (scale.x.whole == 1 && !scale.x.fraction) {
                offset = Store_Bytes(src, size);
            } else {
                const auto words = batch.bytes.size();
                offset = unsigned(words * sizeof(unsigned));
                batch.bytes.resize(words + (size + 3u) / 4u);
                auto* out = reinterpret_cast<unsigned char*>(batch.bytes.data() + words);
                auto step = scale.x;
                unsigned sample = 0;
                for (unsigned x = 0; x < size; x += 2) {
                    std::memcpy(out + x, src + 2u * sample, 2);
                    sample += step.Advance();
                }
            }
        }
        batch.rows.push_back({offset, size, SpriteRasterRow::FlatDepth});
    }
    return true;
}

static bool Queue_Surface_Image(Surface& dest, const Rect& target, const Surface& source,
    const Rect& samples, bool transparent, const SurfaceScale* scale)
{
    const auto rows = std::size_t((std::min)(target.Height, samples.Height));
    const auto words = rows * ((unsigned(target.Width) + 1u) / 2u);
    if (batch.bytes.size() + words > UINT_MAX / sizeof(unsigned) ||
        batch.rows.size() + target.Height > UINT_MAX / sizeof(SpriteRasterRow)) return false;

    // Resolve the read only. Overlapping self-copies also sample the old
    // pixels before any destination write. The batch owns every clipped row.
    const SpriteLockScope suppress(&source);
    Materialize(&source, &samples, "SurfaceCopy.source");
    const auto* pixels = static_cast<const unsigned char*>(source.Lock(samples.Top_Left()));
    if (!pixels) return false;
    if (samples.Width == 1 && samples.Height == 1) {
        unsigned short color;
        std::memcpy(&color, pixels, sizeof(color));
        source.Unlock();
        return (transparent && !color) || Queue_Fill(dest, target, color, 0);
    }
    BatchAppend append;
    try {
        const HudShapeDraw draw{target, pixels, nullptr, source.Stride(), 0, 0,
            SceneRasterMode::HudImage, transparent ? 1u : 0u};
        if (scale ? Append_Scaled_Rows(draw, *scale) :
            Append_Hud_Shape_Rows(draw, Store_Bytes, [](auto row) { batch.rows.push_back(row); })) {
            const auto command = Hud_Shape_Command(draw, append.firstRow, 0, 0);
            batch.pending.push_back({command, &dest, nullptr, 0, nullptr, 0, nullptr, 0});
            append.committed = true;
        }
    } catch (const std::bad_alloc&) {
        // BatchAppend restores the packet before the regular blit retries.
    }
    source.Unlock();
    return append.committed;
}

bool Try_Queue_Surface_Copy(Surface& dest, const Rect& destClip, Rect target,
    const Surface& source, const Rect& sourceClip, Rect samples, bool transparent)
{
    if (!Can_Snapshot_Surface(dest, source) ||
        !XSurface::Clip_Software_Copy(target, destClip, dest.Get_Rect(), samples, sourceClip, source.Get_Rect()))
        return false;
    target += destClip.Top_Left();
    samples += sourceClip.Top_Left();
    if (&source == &dest && samples == target) return true;
    return Queue_Surface_Image(dest, target, source, samples, transparent, nullptr);
}

bool Try_Queue_Scaled_Copy(Surface& dest, const Rect& target, const Surface& source, const Rect& samples,
    const Rect& destRect, const Rect& sourceRect, Point2D skipped, bool transparent)
{
    if (!Can_Snapshot_Surface(dest, source) || !destRect.Is_Valid() || !sourceRect.Is_Valid() ||
        !Contains(dest.Get_Rect(), target) || !Contains(source.Get_Rect(), samples)) return false;
    const SurfaceScale scale{{unsigned(sourceRect.Width), unsigned(destRect.Width), unsigned(skipped.X)},
        {unsigned(sourceRect.Height), unsigned(destRect.Height), unsigned(skipped.Y)}};
    if (!scale.x.Fits(target.Width, samples.Width) || !scale.y.Fits(target.Height, samples.Height)) return false;
    return Queue_Surface_Image(dest, target, source, samples, transparent, &scale);
}
