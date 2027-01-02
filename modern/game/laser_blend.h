// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/rule_diagnostics.h"
#include "ccini.h"
#include <charconv>
#include <string_view>

namespace YR::Display {
// Store the authored override separately so a later map layer can change
// General without overriding explicit weapon values (including zero).
inline int ReadLaserBlend(const CCINIClass& ini, const char* section, int fallback)
{
    constexpr auto key = "Laser.LegacyBlend";
    char raw[128];
    if (!ini.Get_String(section, key, "", raw, sizeof(raw))) return fallback;
    std::string_view text(raw);
    const bool percent = text.ends_with('%');
    if (percent) text.remove_suffix(1);
    if (text.starts_with('+')) text.remove_prefix(1);
    double value{};
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, value);
    const double scale = percent ? 100. : 1.;
    if (parsed.ec != std::errc{} || parsed.ptr != end || !(value >= 0 && value <= scale)) {
        YR::RuleDiagnostics::Warn(ini, section, key, raw, "expected 0..1 or 0%..100%");
        return fallback;
    }
    return int(value / scale * 256 + .5);
}
}
