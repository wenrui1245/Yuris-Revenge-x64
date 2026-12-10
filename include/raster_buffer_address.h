// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#ifdef YR_MODERN_BUILD
#include <cstdint>
typedef std::uintptr_t RasterBufferAddress;
#else
typedef unsigned int RasterBufferAddress;
#endif
