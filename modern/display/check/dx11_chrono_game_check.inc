// SPDX-License-Identifier: GPL-3.0-or-later
// This variant links the engine's surfaces, queue and original trigonometric table.
int CheckChronoGame(Device& owner, D3D_DRIVER_TYPE driver)
{
    constexpr int w = 321, h = 209, reserved = 32;
    SceneFormat::Set565();
    std::unique_ptr<DSurface> source(DSurface::Create_Memory_Surface(w, h));
    std::unique_ptr<DSurface> dest(DSurface::Create_Memory_Surface(w, h));
    if (!source || !dest) return Fail("chrono game", "surfaces");
    const Rect full(0, 0, w, h), tactical(0, 0, w, h - reserved);
    ZBuffer depth(tactical);
    ABuffer light(tactical);
    DepthBuffer = &depth;
    AlphaBuffer = &light;
    CompositeSurface = source.get();
    VisibleSurface = dest.get();
    struct Cleanup {
        ~Cleanup()
        {
            Reset_Chrono();
            Clear_Batch();
            batch.frameActive = false;
            Forget_Sprite_Surface(VisibleSurface);
            VisibleSurface = CompositeSurface = nullptr;
            DepthBuffer = nullptr;
            AlphaBuffer = nullptr;
        }
    } cleanup;
    if (!depth.Fill(65535) || !light.Fill(127)) return Fail("chrono game", "initialize rings");
    auto* pixels = static_cast<unsigned short*>(source->Lock());
    if (!pixels) return Fail("chrono game", "source lock");
    for (int i = 0; i < w * h; ++i) pixels[i] = static_cast<unsigned short>(i * 3571);
    source->Unlock();
    batch.frameActive = true;
    if (!Try_Queue_Fill(*source, {18, 20, 84, 46}, 0x07e0) ||
        !Freeze_Chrono(*source, reserved) || batch.pending.size() != 1 ||
        chronoCue.frozen->scene.commands.size() != 1 ||
        chronoCue.frozen->scene.fallback.size() != w * h ||
        chronoCue.frozen->scene.fallback[20 * w + 18] != static_cast<unsigned short>((20 * w + 18) * 3571))
        return Fail("chrono game", "freeze materialized or lost queued content");

    Clear_Batch();
    if (!Set_Chrono_White()) return Fail("chrono game", "hold tick");
    Draw_Chrono(*source, tactical);
    if (batch.pending.size() != 1 || batch.pending.front().command.mode != SceneRasterMode::Solid)
        return Fail("chrono game", "white not queued");
    Clear_Batch();
    if (!Set_Chrono_Rotation(0.322f, 97)) return Fail("chrono game", "phase");
    Draw_Chrono(*source, tactical);
    if (!Try_Queue_White_Blend(*source, h - reserved, 37) ||
        !Try_Queue_Fill(*source, {130, 120, 57, 13}, 0xf800)) return Fail("chrono game", "overlay");
    {
        SpriteCopyScope copy(dest.get(), full, source.get(), full);
        if (!copy.Copy_Visible_Base()) return Fail("chrono game", "base copy");
        copy.Commit();
    }
    if (!published.chrono || published.commands.size() != 3 || published.chrono->replayed)
        return Fail("chrono game", "publication forced a replay");
    const std::weak_ptr<FrozenScene> lifetime = published.chrono;
    Reset_Chrono();
    Clear_Batch();
    if (lifetime.expired() || Set_Chrono_White()) return Fail("chrono game", "source lifetime");

    const SpriteLockScope lock(dest.get());
    const auto* base = static_cast<const unsigned short*>(dest->Lock());
    if (!base) return Fail("chrono game", "published underlay");
    Scene reference(w, h, 0);
    reference.command.mode = SceneRasterMode::Chrono;
    // Keep the CPU oracle full-sized even when the GPU receives implicit far Z.
    if (published.depth.empty()) std::fill(reference.depth.begin(), reference.depth.end(), 0xffffu);
    else reference.depth = published.depth;
    for (int y = 0; y < h; ++y)
        std::copy_n(base + y * w, w, reference.color.data() + y * reference.stride);
    dest->Unlock();
    Dx11SpriteRaster raster;
    const auto render = [&](Device& gpu) {
        allocationCount = uploadCount = 0;
        const auto view = published.chrono->Resolve(*gpu.device.Get(), *gpu.context.Get());
        if (!view.source || published.chrono->Resolve(*gpu.device.Get(), *gpu.context.Get()).source != view.source)
            return static_cast<ID3D11ShaderResourceView*>(nullptr);
        allocationCount = uploadCount = 0;
        auto input = reference.Native({});
        input.commands = published.commands;
        input.rows = published.rows;
        input.bytes = published.bytes;
        input.tables = published.tables;
        input.planes.depth = published.depth;
        input.planes.alpha = published.alpha;
        input.chrono = view;
        return raster.Render(*gpu.device.Get(), *gpu.context.Get(), input);
    };
    auto* first = render(owner);
    if (!first || published.chrono->replayed) return Fail("chrono game", "first resolve");
    Device replacement;
    if (FAILED(replacement.Create(driver))) return Fail("chrono game", "replacement device");
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> keep = first;
    Release_Sprite_Device();
    if (!published.chrono || published.chrono->owner || published.chrono->view || published.chrono->replayed)
        return Fail("chrono game", "device release lost the cut or retained its GPU view");
    auto* retry = render(replacement);
    if (!retry || published.chrono->replayed) return Fail("chrono game", "device recovery");
    Replay_Published(reference.color.data(), int(reference.stride));
    if (CheckPixels(owner, *keep.Get(), reference, "chrono game device 1") ||
        CheckPixels(replacement, *retry, reference, "chrono game device 2")) return 1;
    Forget_Sprite_Surface(dest.get());
    if (!lifetime.expired()) return Fail("chrono game", "publication retained source after release");
    return 0;
}
