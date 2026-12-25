// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>

namespace YR::Display {
struct CloudMotion {
    static constexpr int steps = 20, period = 512 * 60 * steps;
    int lastFrame{}, phase{};
    static float Speed(float value) noexcept {
        return std::isfinite(value) ? std::clamp(value, 0.f, 4.f) : 1.f;
    }
    void Begin(int frame) noexcept { lastFrame = frame; phase = 0; }
    void Update(int frame, float speed) noexcept {
        const auto delta = int64_t(frame) - lastFrame;
        lastFrame = frame;
        if (!delta) return;
        const int rate = int(Speed(speed) * steps + 0.5f);
        auto next = (phase + delta * rate) % period;
        if (next < 0) next += period;
        phase = int(next);
    }
    float Seconds() const noexcept { return float(phase) / (60 * steps); }
};
inline thread_local CloudMotion cloudMotion;
struct CloudFrame { float time{}, opacity{}; };
class CloudPublication {
    std::atomic<uint64_t> value{};
public:
    void Publish(CloudFrame frame) noexcept { value.store(std::bit_cast<uint64_t>(frame),std::memory_order_release); }
    CloudFrame Read() const noexcept { return std::bit_cast<CloudFrame>(value.load(std::memory_order_acquire)); }
};
static_assert(std::atomic<uint64_t>::is_always_lock_free && sizeof(CloudFrame)==sizeof(uint64_t));
inline CloudPublication cloudFrame;
} // namespace YR::Display
