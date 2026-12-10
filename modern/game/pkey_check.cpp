// SPDX-License-Identifier: GPL-3.0-or-later
#include "pk.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

namespace {

// Reproducible input for this regression only, not a cryptographic RNG.
class FixtureStraw final : public Straw {
public:
    explicit FixtureStraw(std::uint32_t seed) : random(seed) {}
    int Get(void* buffer, int size) override
    {
        auto bytes = static_cast<unsigned char*>(buffer);
        for (int i = 0; i < size; ++i) bytes[i] = static_cast<unsigned char>(random());
        return size;
    }
private:
    std::mt19937 random;
};

bool IsSmallPrime(std::uint32_t value)
{
    if (value < 2) return false;
    for (std::uint32_t divisor = 2; divisor * divisor <= value; ++divisor) {
        if (value % divisor == 0) return false;
    }
    return true;
}

bool CheckPrimeGeneration()
{
    FixtureStraw random(12345);
    for (int i = 0; i < 8; ++i) {
        const BigInt prime = Generate_Prime(random, 16, static_cast<const BigInt*>(nullptr));
        const digit* words = prime;
        if (prime.BitCount() != 16 || !IsSmallPrime(words[0])
            || !IsSmallPrime((words[0] - 1) / 2)) return false;
    }
    return true;
}

bool CheckKeyRoundTrip(std::uint32_t seed)
{
    FixtureStraw random(seed);
    PKey publicKey, privateKey;
    PKey::Generate(random, 16, publicKey, privateKey);

    std::array<unsigned char, 260> modulus{}, publicExponent{}, privateExponent{}, otherModulus{};
    const int size = publicKey.Encode_Modulus(modulus.data());
    if (size <= 0 || privateKey.Encode_Modulus(otherModulus.data()) != size
        || std::memcmp(modulus.data(), otherModulus.data(), size) != 0) return false;
    publicKey.Encode_Exponent(publicExponent.data());
    privateKey.Encode_Exponent(privateExponent.data());
    PKey restoredPublic(publicExponent.data(), modulus.data());
    PKey restoredPrivate(privateExponent.data(), modulus.data());

    const int plainBlock = publicKey.Plain_Block_Size();
    const int cryptBlock = publicKey.Crypt_Block_Size();
    if (plainBlock != 3 || cryptBlock != 4
        || restoredPrivate.Plain_Block_Size() != plainBlock) return false;
    std::vector<unsigned char> plain(plainBlock * 3), encrypted(cryptBlock * 3 + 1, 0xCD);
    std::vector<unsigned char> decoded(plain.size() + 1, 0xCD);
    for (std::size_t i = 0; i < plain.size(); ++i) plain[i] = static_cast<unsigned char>(i * 37 + seed);
    if (restoredPublic.Encrypt(plain.data(), static_cast<int>(plain.size()), encrypted.data()) != cryptBlock * 3
        || restoredPrivate.Decrypt(encrypted.data(), cryptBlock * 3, decoded.data()) != plainBlock * 3
        || std::memcmp(plain.data(), decoded.data(), plain.size()) != 0
        || encrypted.back() != 0xCD || decoded.back() != 0xCD) return false;

    // An incomplete block must not emit output.
    unsigned char sentinel = 0xA5;
    return restoredPublic.Encrypt(plain.data(), plainBlock - 1, &sentinel) == 0
        && restoredPrivate.Decrypt(encrypted.data(), cryptBlock - 1, &sentinel) == 0
        && sentinel == 0xA5;
}

} // namespace

int main()
{
    static_assert(sizeof(void*) == 8);
    if (!CheckPrimeGeneration() || !CheckKeyRoundTrip(12345) || !CheckKeyRoundTrip(67890)) {
        std::fputs("x64 prime generation or key round trip failed.\n", stderr);
        return 1;
    }
    std::puts("x64 key generation: real prime helper, DER restore and block round trips passed.");
    return 0;
}
