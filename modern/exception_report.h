// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <windows.h>

namespace ExceptionReport {

void Format(char* destination, std::size_t capacity, const EXCEPTION_POINTERS* exception);

} // namespace ExceptionReport
