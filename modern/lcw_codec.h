// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace LCW {

constexpr std::size_t EncodedCapacity(std::size_t size)
{
    return size + (size + 62) / 63 + 1;
}

// Return the number of bytes produced, or -1 for an invalid block or short buffer.
int Encode(std::span<const std::uint8_t> input, std::span<std::uint8_t> output);
int Decode(std::span<const std::uint8_t> input, std::span<std::uint8_t> output);

// VQA streams can use relative long references and may stop at the output limit.
int Decode_VQA(std::span<const std::uint8_t> input, std::span<std::uint8_t> output, bool implicitEnd);

}
