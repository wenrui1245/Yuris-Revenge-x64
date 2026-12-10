// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace NetworkProtocol {
// Bump the revision when the x64 event format or deterministic rules change.
inline constexpr std::int32_t Version = 0x64010001;
}
int Channel_Version(void);
