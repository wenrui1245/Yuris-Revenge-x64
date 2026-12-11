// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <charconv>
#include <cstdint>
#include <optional>
#include <string_view>

struct AISlotsType;

namespace SkirmishSeed {

inline std::optional<std::uint32_t> Parse(std::string_view text)
{
    if (text.empty()) return std::nullopt;
    std::uint32_t seed = 0;
    const auto* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, seed);
    if (result.ec != std::errc{} || result.ptr != end) return std::nullopt;
    return seed;
}

AISlotsType EmptyAISlots();
void PrepareSlots(const AISlotsType& ai_slots, int country, int color, int start,
    int team, std::optional<std::uint32_t> seed);

} // namespace SkirmishSeed
