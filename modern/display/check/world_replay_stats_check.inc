// SPDX-License-Identifier: GPL-3.0-or-later
bool CheckWorldReplayStats()
{
    using namespace YR::Display::WorldReplay;
    CHECK(Identify("SpriteCopyScope.source") == Source::CopySource &&
        Identify("DSurface.Lock") == Source::Lock && Identify("unknown asset name") == Source::Other);
    CHECK(Area(100000, 100000) == 10000000000ull && !Area(-1, 20) && !Area(20, 0));
    Totals sample{};
    auto& selected = sample.rows[unsigned(Kind::Selected)][unsigned(Source::CopySource)];
    selected.Add(60, 7, 4, 900, true);
    selected.Add(20, 3, 1, 100, false);
    CHECK(selected.calls == 2 && selected.failures == 1 && selected.area == 80 &&
        selected.commands == 10 && selected.dependencies == 5 && selected.ticks == 1000 && selected.maxTicks == 900);
    CHECK(!sample.rows[unsigned(Kind::Published)][unsigned(Source::CopySource)].calls);
    // No FrameCost sample means no statistics and no extra timer endpoint.
    const auto before = totals.calls;
    struct RestoreReporting {
        bool reporting = FrameCost::active;
        ~RestoreReporting() { FrameCost::active = reporting; }
    } restore;
    FrameCost::active = false;
    {
        FrameCost::Timer cost(FrameCost::ReplaySelected, false);
        Scope disabled(cost, Kind::Selected, "DSurface.Lock", 12, 3);
        CHECK(!disabled.row && !cost.start);
    }
    FrameCost::active = restore.reporting;
    CHECK(totals.calls == before);
    bool isolated{};
    std::thread worker([&] {
        isolated = totals.calls == 0;
        totals.calls = 19;
    });
    worker.join();
    CHECK(isolated && totals.calls == before);
    const auto sealed = std::exchange(sample, Totals{});
    CHECK(sealed.rows[unsigned(Kind::Selected)][unsigned(Source::CopySource)].calls == 2 &&
        !sample.rows[unsigned(Kind::Selected)][unsigned(Source::CopySource)].calls);
    std::puts("PASS replay summaries: caller separation, dependencies, failures, 64-bit area, timer gating, thread ownership and drain.");
    return true;
}
