// SPDX-License-Identifier: GPL-3.0-or-later
#include "lcw_codec.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "crc.h"
#include "lcwpipe.h"
#include "lcwstraw.h"
#include "vector.h"

namespace {

using Byte = std::uint8_t;

void Require(bool condition, const char* check)
{
    if (!condition) {
        throw std::runtime_error(check);
    }
}

class MemorySource final : public Straw {
public:
    explicit MemorySource(std::span<const Byte> bytes) : remaining(bytes) {}
    int Get(void* dest, int length) override
    {
        const auto count = std::min(remaining.size(), static_cast<std::size_t>(length));
        if (count != 0) {
            std::memcpy(dest, remaining.data(), count);
        }
        remaining = remaining.subspan(count);
        return static_cast<int>(count);
    }
private:
    std::span<const Byte> remaining;
};

class MemorySink final : public Pipe {
public:
    int Put(const void* source, int length) override
    {
        const auto* bytes = static_cast<const Byte*>(source);
        data.insert(data.end(), bytes, bytes + length);
        return length;
    }
    std::vector<Byte> data;
};

void CheckCodec()
{
    // A literal followed by relative and absolute overlapping copies, a
    // short fill, and a long absolute copy. This fixture uses the old format.
    const std::array<Byte, 17> sample{0x81, 'A', 0x00, 0x01, 0xc0, 0x00, 0x00,
        0xfe, 0x02, 0x00, 'B', 0xff, 0x02, 0x00, 0x07, 0x00, 0x80};
    std::array<Byte, 11> pixels{};
    Require(LCW::Decode(sample, pixels) == 11, "legacy LCW fixture length");
    Require(std::memcmp(pixels.data(), "AAAAAAABBBB", pixels.size()) == 0, "legacy LCW fixture contents");
    Require(LCW::Decode(std::span(sample).first(16), pixels) == -1, "missing end marker");
    Require(LCW::Decode(sample, std::span(pixels).first(10)) == -1, "short destination");
    Require(LCW::Decode(std::array<Byte, 3>{0x00, 0x01, 0x80}, pixels) == -1,
        "early back reference");
    Require(LCW::Decode(std::array<Byte, 2>{0xff, 0x04}, pixels) == -1, "truncated absolute copy");
    std::array<Byte, 1> empty{};
    Require(LCW::Encode({}, empty) == 1 && empty[0] == 0x80, "empty LCW block");
}

void CheckStreams()
{
    // Incompressible and repetitive data cross both a full default block
    // and a short flush block on the Pipe and Straw code paths.
    std::vector<Byte> input(19501);
    std::uint32_t state = 71;
    for (auto& byte : input) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        byte = static_cast<Byte>(state);
    }
    std::fill(input.begin() + 10000, input.begin() + 11500, 19);

    MemorySink packed;
    LCWPipe compressor(LCWPipe::COMPRESS);
    compressor.Put_To(&packed);
    compressor.Put(input.data(), 5500);
    compressor.Put(input.data() + 5500, static_cast<int>(input.size()) - 5500);
    compressor.Flush();

    LCWStraw decoder(LCWStraw::DECOMPRESS);
    MemorySource packedSource(packed.data);
    decoder.Get_From(&packedSource);
    std::vector<Byte> decoded(input.size());
    Require(decoder.Get(decoded.data(), static_cast<int>(decoded.size())) == decoded.size()
        && input == decoded, "pipe compression and straw decompression");

    MemorySource rawSource(input);
    LCWStraw encoder(LCWStraw::COMPRESS);
    encoder.Get_From(&rawSource);
    std::vector<Byte> encoded(input.size() * 2);
    const int encodedSize = encoder.Get(encoded.data(), static_cast<int>(encoded.size()));
    MemorySink clear;
    LCWPipe decompressor(LCWPipe::DECOMPRESS);
    decompressor.Put_To(&clear);
    decompressor.Put(encoded.data(), 1);
    decompressor.Put(encoded.data() + 1, encodedSize - 1);
    Require(clear.data == input, "straw compression and split pipe decompression");
}

void CheckVectorPointerID()
{
    using Word = std::uint32_t;
    std::array<Word, 6> storage{5, 11, 13, 17, 19, 23};
    Word* start = storage.data() + 1;
    VectorClass<Word> items(3, start);
    Require(items.ID(start) == 0 && items.ID(start + 2) == 2, "vector pointer indices");
    Require(items.ID(storage.data()) == -1 && items.ID(start + 3) == -1
        && items.ID(start + 4) == -1 && items.ID(nullptr) == -1, "out-of-range vector pointers");
    const auto* interior = reinterpret_cast<const Word*>(reinterpret_cast<const Byte*>(start) + 1);
    Require(items.ID(interior) == -1, "address inside a vector element has no index");
    Require(items.ID(Word{13}) == 1, "vector value search");

    if constexpr (sizeof(std::uintptr_t) > sizeof(std::uint32_t)) {
        const auto address = reinterpret_cast<std::uintptr_t>(start + 1);
        const auto otherAddress = address ^ static_cast<std::uintptr_t>(std::uint64_t{1} << 32);
        Require(items.ID(reinterpret_cast<const Word*>(otherAddress)) == -1,
            "matching low 32 bits do not identify an element");
    }
    std::cout << "Vector storage address: 0x" << std::hex << reinterpret_cast<std::uintptr_t>(start)
              << std::dec << '\n';

    DynamicVectorClass<Word> dynamic(3);
    Require(dynamic.Add(11) && dynamic.ID(&dynamic[0]) == 0 && dynamic.ID(&dynamic[2]) == 2,
        "vector pointer lookup uses allocated capacity");
    Require(dynamic.Resize(1) && dynamic.ID(&dynamic[0]) == 0, "vector pointer indices after resize");

    items.Clear();
    Require(items.ID(start) == -1 && items.ID(nullptr) == -1, "cleared vector has no indices");
}

} // namespace

int main()
{
    try {
        CheckCodec();
        CheckStreams();
        CheckVectorPointerID();
        Require(CRC::String("123456789", 0) == 0xcbf43926u, "CRC32 fixture");
        std::cout << "Core checks passed (" << sizeof(void*) * 8 << "-bit)\n";
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
