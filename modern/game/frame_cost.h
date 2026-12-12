// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

namespace FrameCost {
enum Stage { Work, Render, Logic, Shroud, Teams, Lighting, Objects, Houses, Count };
struct Distribution {
    // 0.1 ms buckets through 100 ms. Keep the true maximum even for overflow.
    unsigned bins[1001]{};
    unsigned samples{};
    unsigned worst{};
    unsigned long long total{};

    void Record(unsigned us) {
        ++bins[us >= 100000 ? 1000 : us / 100];
        ++samples;
        if (us > worst) worst = us;
        total += us;
    }
    unsigned Percentile(unsigned percent) const {
        auto rank = (static_cast<unsigned long long>(samples) * percent + 99) / 100;
        for (unsigned i = 0; i < 1001; ++i) {
            if (bins[i] >= rank) return i * 100;
            rank -= bins[i];
        }
        return 0;
    }
};
constexpr unsigned Group(unsigned frame) {
    return frame % 120 == 0 ? 2 : frame % 8 == 0 ? 1 : 0;
}

inline bool active = false;
void Begin(unsigned frame);
void Finish();
void Flush();
long long Now();
void Record(Stage stage, long long start);
struct Timer {
    Stage stage;
    long long start;
    explicit Timer(Stage s) : stage(s), start(active ? Now() : 0) {}
    void Stop() {
        if (start) {
            Record(stage, start);
            start = 0;
        }
    }
    ~Timer() { Stop(); }
};
}
