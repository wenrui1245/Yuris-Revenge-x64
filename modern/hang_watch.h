// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <windows.h>

namespace ExceptionReport::Hang {

enum class Phase : unsigned char { Idle, Input, Display, Simulation, Commands, Callback };

// One producer, the game thread. A new sequence distinguishes repeated
// passes through the same phase even if the simulation frame is held.
inline std::atomic<std::uint64_t> progress{};
inline unsigned sequence{};
bool Start(HWND window, const wchar_t* log);

class Tick {
    std::uint64_t stamp{};
public:
    Tick(bool active, unsigned frame, HWND window, const wchar_t* log) {
        if (!active) return;
        static const bool running = Start(window, log);
        if (!running) return;
        stamp = (std::uint64_t(frame) << 32) | ((++sequence & 0xffffffu) << 8);
        Mark(Phase::Input);
    }
    Tick(const Tick&) = delete;
    Tick& operator=(const Tick&) = delete;
    void Mark(Phase phase) const {
        if (stamp) progress.store(phase == Phase::Idle ? 0 : stamp | unsigned(phase), std::memory_order_release);
    }
    ~Tick() { Mark(Phase::Idle); }
};

// Sampled only by the timer. Do not reissue for an unchanged phase, or
// fill the user's disk if a struggling device repeatedly stops responding.
struct Detector {
    static constexpr std::uint64_t thresholdMs = 6000;
    std::uint64_t last{}, since{};
    bool reported{};
    unsigned attempts{};

    bool Due(std::uint64_t sample, std::uint64_t now) {
        if (sample != last) {
            last = sample;
            since = now;
            reported = false;
        }
        if (!sample || reported || attempts >= 2 || now - since < thresholdMs) return false;
        reported = true;
        ++attempts;
        return true;
    }
};
} // namespace ExceptionReport::Hang
