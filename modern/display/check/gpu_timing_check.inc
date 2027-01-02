// SPDX-License-Identifier: GPL-3.0-or-later
// Included in the real presenter fixture; query readiness is synchronized by
// screenshot readback here only. Production timing never flushes or waits.
bool CheckGpuTimingOverlap()
{
    auto& p = display.presenter;
    if (!Dx11Presenter::World_Raster_Enabled()) return true;
    struct Restore {
        RenderBudget budget = renderBudget;
        bool reporting = FrameCost::active;
        ~Restore() { renderBudget = budget; FrameCost::active = reporting; }
    } restore;
    FrameCost::active = false;
    renderBudget = {};
    // A delayed query left by this isolated check cannot update the restored
    // production observer, even if its previous revision happened to be zero.
    renderBudget.revision = restore.budget.revision + 1;
    renderBudget.observing = renderBudget.actualGPU = true;
    std::array<unsigned short, Width * Height> base{};
    base.fill(0xf800);
    const SpriteRasterCommand mark{X, Y, 1, 1, 0, 0, 0, 0, 0x07e0, SceneRasterMode::Solid, 0};
    const SpriteRasterRow row{};
    SpriteRasterInput input{Width, Height, {}, {}, {&mark, 1}, {&row, 1}, {}, {}};
    input.planes.color = base.data();
    input.planes.pitch = Width * sizeof(base[0]);
    const ScenePresentation view{Frame_Layout(), Get_Bloom_Settings(), false};
    unsigned readbacks{};
    for (unsigned frame = 0; frame != 48; ++frame) {
        bool started{};
        // Deliberately keep the old buffer unpresented. Starting statistics
        // must not turn any of these eligible loans into synchronous raster.
        CHECK(p.Draw_Then_Present([&]() -> HRESULT {
            started = p.Begin_World_Raster(input, nullptr, view);
            return S_FALSE;
        }) == S_FALSE);
        CHECK(started && p.World_Raster_Active());
        PendingSceneComposition claim{};
        const bool cancel = frame == 17 || frame == 34;
        CHECK(p.Finish_World_Raster(claim, cancel) == (cancel ? E_ABORT : S_OK));
        CHECK(!p.World_Raster_Active());
        if (cancel) { CHECK(!claim); continue; }
        CHECK(claim);
        CHECK(p.Draw_Then_Present([&]() -> HRESULT {
            CHECK(p.Compose_Scene(claim) == S_OK && !claim);
            CHECK(p.Capture_Screenshot([&](const ScreenshotFrame&) { ++readbacks; return true; }));
            return S_FALSE;
        }) == S_FALSE);
    }
    CHECK(readbacks == 46 && renderBudget.samples > 0);
    // Synchronous deferred submission must retain its claim while observing,
    // just like the worker path. Abandoning it must close the query interval.
    PendingSceneComposition abandoned{};
    CHECK(p.Draw_Then_Present([&]() -> HRESULT {
        CHECK(p.Submit_Sprite_Scene(input, nullptr, &view, &abandoned) == S_OK && abandoned);
        return S_FALSE;
    }) == S_FALSE);
    CHECK(p.Draw_Then_Present([&]() -> HRESULT {
        CHECK(p.Compose_Scene(abandoned) == E_UNEXPECTED && !abandoned);
        return S_FALSE;
    }) == S_FALSE);
    std::puts("PASS GPU timing preserves 48 asynchronous loans, cancellation, budget samples and deferred composition.");
    return true;
}
