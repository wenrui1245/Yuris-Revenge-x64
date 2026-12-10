// SPDX-License-Identifier: GPL-3.0-or-later
#include "lcw_codec.h"

#include "lcw.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <functional>
#include <limits>
#include <vector>

namespace {

using Byte = std::uint8_t;
constexpr std::size_t MaxOffset = 0xffff;
constexpr std::size_t NoLimit = std::numeric_limits<std::size_t>::max();

enum class DecodeMode { Classic, Vqa, VqaImplicitEnd };

int DecodeBlock(const Byte* input, std::size_t inputSize, Byte* output, std::size_t outputSize,
    DecodeMode mode = DecodeMode::Classic)
{
    const bool vqa = mode != DecodeMode::Classic;
    const bool relative = vqa && inputSize != 0 && input[0] == 0;
    std::size_t read = relative ? 1 : 0;
    if (read == inputSize) return -1;

    std::size_t written = 0;
    while (read < inputSize) {
        const auto remaining = outputSize - written;
        if (vqa && remaining == 0) return static_cast<int>(written);

        const unsigned command = input[read++];
        if (command == 0x80) {
            return static_cast<int>(written);
        }

        if ((command & 0xc0) == 0x80) {
            std::size_t count = command & 0x3f;
            if (vqa) count = std::min(count, remaining);
            if (count > inputSize - read || count > remaining) {
                return -1;
            }
            std::memmove(output + written, input + read, count);
            read += count;
            written += count;
            continue;
        }

        if (command == 0xfe) {
            if (inputSize - read < 3) {
                return -1;
            }
            std::size_t count = input[read] | (input[read + 1] << 8);
            if (vqa) count = std::min(count, remaining);
            if (count > remaining) {
                return -1;
            }
            if (count != 0) {
                std::memset(output + written, input[read + 2], count);
            }
            read += 3;
            written += count;
            continue;
        }

        std::size_t count;
        std::size_t from;
        if ((command & 0x80) == 0) {
            if (read == inputSize) {
                return -1;
            }
            const std::size_t distance = ((command & 0x0f) << 8) | input[read++];
            if (distance == 0 || distance > written) {
                return -1;
            }
            count = (command >> 4) + 3;
            from = written - distance;
        } else {
            if (command == 0xff) {
                if (inputSize - read < 4) {
                    return -1;
                }
                count = input[read] | (input[read + 1] << 8);
                read += 2;
            } else {
                count = (command & 0x3f) + 3;
            }
            if (inputSize - read < 2) {
                return -1;
            }
            from = input[read] | (input[read + 1] << 8);
            read += 2;
            if (vqa && count == 0) continue;
            if (relative) {
                if (from == 0 || from > written) return -1;
                from = written - from;
            }
        }

        if (vqa) count = std::min(count, remaining);
        if (from >= written || count > remaining) {
            return -1;
        }
        for (std::size_t i = 0; i < count; ++i) {
            output[written++] = output[from++];
        }
    }
    if ((vqa && written == outputSize) || mode == DecodeMode::VqaImplicitEnd) {
        return static_cast<int>(written);
    }
    return -1;
}

} // namespace

int LCW::Decode(std::span<const Byte> input, std::span<Byte> output)
{
    return DecodeBlock(input.data(), input.size(), output.data(),
        std::min(output.size(), static_cast<std::size_t>(std::numeric_limits<int>::max())));
}

int LCW::Decode_VQA(std::span<const Byte> input, std::span<Byte> output, bool implicitEnd)
{
    if (input.empty()) return -1;
    output = output.first(std::min(output.size(), static_cast<std::size_t>(std::numeric_limits<int>::max())));
    const auto mode = implicitEnd ? DecodeMode::VqaImplicitEnd : DecodeMode::Vqa;
    const std::less<const Byte*> before;
    if (!output.empty() && before(input.data(), output.data() + output.size())
        && before(output.data(), input.data() + input.size())) {
        // In-place packets must remain available until the whole decode succeeds.
        std::vector<Byte> decoded(output.size());
        const int size = DecodeBlock(input.data(), input.size(), decoded.data(), decoded.size(), mode);
        if (size > 0) std::memcpy(output.data(), decoded.data(), size);
        return size;
    }
    return DecodeBlock(input.data(), input.size(), output.data(), output.size(), mode);
}

int LCW::Encode(std::span<const Byte> input, std::span<Byte> output)
{
    if (input.size() > MaxOffset || output.size() < EncodedCapacity(input.size())) {
        return -1;
    }

    // Link positions with the same three-byte prefix. Each index fits in the
    // on-disk block's 16-bit address space; -1 denotes an empty chain.
    std::array<int, 4096> heads;
    heads.fill(-1);
    std::vector<int> previous(input.size());
    const auto hash = [&input](std::size_t position) {
        return ((input[position] * 251u + input[position + 1]) * 251u
            + input[position + 2]) & 4095u;
    };

    std::size_t written = 0;
    std::size_t literal = 0;
    for (std::size_t position = 0; position < input.size();) {
        const std::size_t available = input.size() - position;
        std::size_t run = 1;
        while (run < available && input[position + run] == input[position]) {
            ++run;
        }

        std::size_t match = 0;
        std::size_t from = 0;
        if (run < 65 && available >= 3) {
            for (int candidate = heads[hash(position)]; candidate >= 0; candidate = previous[candidate]) {
                const auto start = static_cast<std::size_t>(candidate);
                std::size_t length = 0;
                while (length < available && input[start + length] == input[position + length]) {
                    ++length;
                }
                const std::size_t minimum = position - start <= 0xfff ? 3 : 4;
                if (length >= minimum && length > match) {
                    match = length;
                    from = start;
                    if (length == available) {
                        break;
                    }
                }
            }
        }

        std::size_t consumed = 1;
        if (run >= 65) {
            output[written++] = 0xfe;
            output[written++] = static_cast<Byte>(run);
            output[written++] = static_cast<Byte>(run >> 8);
            output[written++] = input[position];
            consumed = run;
        } else if (match != 0) {
            const std::size_t distance = position - from;
            if (distance <= 0xfff && match <= 10) {
                output[written++] = static_cast<Byte>(((match - 3) << 4) | (distance >> 8));
                output[written++] = static_cast<Byte>(distance);
            } else {
                if (match <= 64) {
                    output[written++] = static_cast<Byte>(0xc0 | (match - 3));
                } else {
                    output[written++] = 0xff;
                    output[written++] = static_cast<Byte>(match);
                    output[written++] = static_cast<Byte>(match >> 8);
                }
                output[written++] = static_cast<Byte>(from);
                output[written++] = static_cast<Byte>(from >> 8);
            }
            consumed = match;
        } else {
            if (literal == 0 || output[literal - 1] == 0xbf) {
                output[written++] = 0x80;
                literal = written;
            }
            ++output[literal - 1];
            output[written++] = input[position];
        }

        if (run >= 65 || match != 0) {
            literal = 0;
        }
        const std::size_t end = position + consumed;
        for (; position < end && input.size() - position >= 3; ++position) {
            auto& head = heads[hash(position)];
            previous[position] = head;
            head = static_cast<int>(position);
        }
        position = end;
    }
    output[written++] = 0x80;
    return static_cast<int>(written);
}

// Legacy entry points for engine callers that have no compressed-size argument.
int LCW_Uncomp(const void* source, void* dest, unsigned long length)
{
    const auto limit = static_cast<std::size_t>(std::numeric_limits<int>::max());
    return DecodeBlock(static_cast<const Byte*>(source), NoLimit, static_cast<Byte*>(dest),
        length == 0 ? limit : std::min(limit, static_cast<std::size_t>(length)));
}

extern "C" unsigned long __cdecl LCW_Uncompress(void* source, void* dest, unsigned long length)
{
    return static_cast<unsigned long>(LCW_Uncomp(source, dest, length));
}

int LCW_Comp(const void* source, void* dest, int length)
{
    if (length < 0 || static_cast<std::size_t>(length) > MaxOffset) {
        return -1;
    }
    const auto size = static_cast<std::size_t>(length);
    return LCW::Encode({static_cast<const Byte*>(source), size},
        {static_cast<Byte*>(dest), LCW::EncodedCapacity(size)});
}
