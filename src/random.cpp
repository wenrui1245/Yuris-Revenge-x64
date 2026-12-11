// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "random.h"

// FUNCTION: GAMEMD 0x0065C640
int RandomClass::operator ()(void)
{
	Seed = (Seed * MULT_CONSTANT) + ADD_CONSTANT;

	return((Seed >> THROW_AWAY_BITS) & (~((~0) << SIGNIFICANT_BITS)));
}

// FUNCTION: GAMEMD 0x0065C660
int RandomClass::operator() (int minval, int maxval)
{
	return(Pick_Random_Number(*this, minval, maxval));
}

// FUNCTION: GAMEMD 0x0065C6D0
Random2Class::Random2Class(unsigned seed) :
	Index1(0),
	Index2(103)
{
	Random3Class random(seed);

	for (int index = 0; index < TABLE_SIZE; index++) {
		Table[index] = random;
	}
	unknown_00 = false;
}

#if defined(YR_MODERN_BUILD) && defined(_WIN64)
unsigned long long Random2Class::Diagnostic_State_Hash(void) const
{
	static_assert(sizeof(unsigned) == 4);
	// Hash initialized fields explicitly; never consume a number or hash padding.
	unsigned long long hash = 14695981039346656037ULL;
	auto add = [&hash](unsigned value) {
		for (unsigned byte = 0; byte < 4; ++byte) {
			hash = (hash ^ ((value >> (8 * byte)) & 0xff)) * 1099511628211ULL;
		}
	};
	add(unknown_00 ? 1U : 0U);
	add(static_cast<unsigned>(Index1));
	add(static_cast<unsigned>(Index2));
	for (int value : Table) add(static_cast<unsigned>(value));
	return hash;
}
#endif

// FUNCTION: GAMEMD 0x0065C780
int Random2Class::operator() (void)
{
	if (unknown_00) return(0);

	Table[Index1] ^= Table[Index2];
	int val = Table[Index1];

	Index1++;
	Index2++;

	if (Index1 >= TABLE_SIZE) Index1 = 0;
	if (Index2 >= TABLE_SIZE) Index2 = 0;

	return(val);
}

// FUNCTION: GAMEMD 0x0065C7E0
int Random2Class::operator() (int minval, int maxval)
{
	return(Pick_Random_Number(*this, minval, maxval));
}

// FUNCTION: GAMEMD 0x0065C890
Random3Class::Random3Class(unsigned seed1, unsigned seed2) :
	Seed(seed1),
	Index(seed2)
{
}

// FUNCTION: GAMEMD 0x0065C8B0
int Random3Class::operator() (void)
{
	int loword = Seed;
	int hiword = Index++;
	for (int i = 0; i < 4; i++) {
		int hihold  = hiword;
		int temp    = hihold ^  Mix1[i];
		int itmpl   = temp   &  0xffff;
		int itmph   = temp   >> 16;
		temp    = itmpl * itmpl + ~(itmph * itmph);
		temp    = (temp >> 16) | (temp << 16);
		hiword  = loword ^ ((temp ^ Mix2[i]) + itmpl * itmph);
		loword  = hihold;
	}
	return(hiword);
}

// FUNCTION: GAMEMD 0x0065C910
int Random3Class::operator() (int minval, int maxval)
{
	return(Pick_Random_Number(*this, minval, maxval));
}

int Random3Class::Mix1[TABLE_SIZE] = {
	static_cast<int>(0x0baa96887u), 0x01e17d32c, 0x003bcdc3c, 0x00f33d1b2,
	0x076a6491d, static_cast<int>(0x0c570d85du), static_cast<int>(0x0e382b1e3u), 0x078db4362,
	0x07439a9d4, static_cast<int>(0x09cea8ac5u), static_cast<int>(0x089537c5cu), 0x02588f55d,
	0x0415b5e1d, 0x0216e3d95, static_cast<int>(0x085c662e7u), 0x05e8ab368,
	0x03ea5cc8c, static_cast<int>(0x0d26a0f74u), static_cast<int>(0x0f3a9222bu), 0x048aad7e4
};

int Random3Class::Mix2[TABLE_SIZE] = {
	0x04b0f3b58, static_cast<int>(0x0e874f0c3u), 0x06955c5a6, 0x055a7ca46,
	0x04d9a9d86, static_cast<int>(0x0fe28a195u), static_cast<int>(0x0b1ca7865u), 0x06b235751,
	static_cast<int>(0x09a997a61u), static_cast<int>(0x0aa6e95c8u), static_cast<int>(0x0aaa98ee1u), 0x05af9154c,
	static_cast<int>(0x0fc8e2263u), 0x0390f5e8c, 0x058ffd802, static_cast<int>(0x0ac0a5ebau),
	static_cast<int>(0x0ac4874f6u), static_cast<int>(0x0a9df0913u), static_cast<int>(0x086be4c74u), static_cast<int>(0x0ed2c123bu)
};

extern double const RMGRandomScale = 2.3283064370807974e-10;
