// SPDX-License-Identifier: GPL-3.0-or-later
#include "blowfish.h"
#include "blowpipe.h"
#include "blwstraw.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

namespace {

using Block = std::array<unsigned char, 8>;
constexpr Block zeros{};
constexpr Block ones{0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
constexpr Block encrypted_zeros{0x4e, 0xf9, 0x97, 0x45, 0x61, 0x98, 0xdd, 0x78};
constexpr Block encrypted_ones{0x51, 0x86, 0x6f, 0xd5, 0xb8, 0x5e, 0xcb, 0x8a};

bool Check_Blocks()
{
    BlowfishEngine engine;
    Block decoded{};
    if (engine.Decrypt(ones.data(), 8, decoded.data()) != 8 || decoded != ones) return false;

    engine.Submit_Key(zeros.data(), 8);
    alignas(8) std::array<unsigned char, 12> source{};
    alignas(8) std::array<unsigned char, 13> destination{};
    source[0] = 0x91;
    source[9] = 0x12;
    source[10] = 0x34;
    source[11] = 0x92;
    destination.fill(0xa5);
    if (engine.Encrypt(source.data() + 1, 10, destination.data() + 2) != 8
        || !std::equal(encrypted_zeros.begin(), encrypted_zeros.end(), destination.begin() + 2)
        || destination[0] != 0xa5 || destination[1] != 0xa5 || destination[12] != 0xa5
        || destination[10] != 0x12 || destination[11] != 0x34) return false;
    if (engine.Decrypt(destination.data() + 2, 10, nullptr) != 8
        || !std::equal(source.begin() + 1, source.begin() + 11, destination.begin() + 2)
        || destination[1] != 0xa5 || destination[12] != 0xa5) return false;
    if (engine.Encrypt(source.data() + 9, 2, destination.data() + 2) != 0
        || destination[2] != 0x12 || destination[3] != 0x34) return false;

    engine.Submit_Key(ones.data(), 8);
    Block in_place = ones;
    if (engine.Encrypt(in_place.data(), 8, in_place.data()) != 8 || in_place != encrypted_ones
        || engine.Decrypt(in_place.data(), 8, in_place.data()) != 8 || in_place != ones) return false;
    engine.Submit_Key(nullptr, 0);
    decoded.fill(0);
    return engine.Encrypt(ones.data(), 8, decoded.data()) == 8 && decoded == ones
        && engine.Encrypt(nullptr, 8, decoded.data()) == 0
        && engine.Decrypt(decoded.data(), -1, nullptr) == 0;
}

class Input final : public Straw {
public:
    explicit Input(std::array<unsigned char, 11> bytes) : bytes(bytes) {}
    int Get(void * destination, int length) override
    {
        const int remaining = static_cast<int>(bytes.size()) - consumed;
        const int count = (std::min)(remaining, length);
        std::memcpy(destination, bytes.data() + consumed, count);
        consumed += count;
        return count;
    }

private:
    std::array<unsigned char, 11> bytes;
    int consumed = 0;
};

class Output final : public Pipe {
public:
    int Put(void const * source, int length) override
    {
        if (length > static_cast<int>(bytes.size()) - size) return 0;
        std::memcpy(bytes.data() + size, source, length);
        size += length;
        return length;
    }

    std::array<unsigned char, 11> bytes{};
    int size = 0;
};

bool Check_Streams()
{
    constexpr std::array<unsigned char, 11> plain{0, 0, 0, 0, 0, 0, 0, 0, 0x12, 0x34, 0x56};
    std::array<unsigned char, 11> cipher = plain;
    std::copy(encrypted_zeros.begin(), encrypted_zeros.end(), cipher.begin());
    Output output;
    BlowPipe writer(BlowPipe::ENCRYPT);
    writer.Put_To(&output);
    writer.Key(zeros.data(), 8);
    if (writer.Put(plain.data(), 3) != 0 || writer.Put(plain.data() + 3, 8) != 8
        || writer.Flush() != 3 || output.size != 11 || output.bytes != cipher) return false;

    Input input(cipher);
    BlowStraw reader(BlowStraw::DECRYPT);
    reader.Get_From(&input);
    reader.Key(zeros.data(), 8);
    std::array<unsigned char, 12> decoded{};
    decoded.back() = 0xa5;
    return reader.Get(decoded.data(), 5) == 5
        && reader.Get(decoded.data() + 5, 7) == 6
        && reader.Get(decoded.data(), 1) == 0
        && std::equal(plain.begin(), plain.end(), decoded.begin()) && decoded.back() == 0xa5;
}

} // namespace

int main()
{
    static_assert(sizeof(void *) == 8);
    if (!Check_Blocks()) {
        std::fputs("Native Blowfish block regression failed.\n", stderr);
        return 1;
    }
    if (!Check_Streams()) {
        std::fputs("Native Blowfish streaming regression failed.\n", stderr);
        return 1;
    }
    std::puts("Native Blowfish known vectors, block handling and streaming passed.");
    return 0;
}
