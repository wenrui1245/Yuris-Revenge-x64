// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "blowfish.h"
#include "assert.h"
#ifndef NO_BLOWFISH_DLL
#include "iblowfish.h"
#endif

// FUNCTION: GAMEMD 0x00437F50
BlowfishEngine::BlowfishEngine(void) :
#ifdef NO_BLOWFISH_DLL
	IsKeyed(false)
#else
	BlockCypher(CLSID_BlowfishObject)
#endif
{
}

// FUNCTION: GAMEMD 0x00437FC0
BlowfishEngine::~BlowfishEngine(void)
{
#ifdef NO_BLOWFISH_DLL
	if (IsKeyed) {
		Submit_Key(NULL, 0);
	}
#endif
}

// FUNCTION: GAMEMD 0x00437FD0
void BlowfishEngine::Submit_Key(void const * key, int length)
{
#ifndef NO_BLOWFISH_DLL
	BlockCypher->Set_Key(length, key);
	return;
#else
	memcpy(P_Encrypt, P_Init, sizeof(P_Init));
	memcpy(P_Decrypt, P_Init, sizeof(P_Init));
	memcpy(bf_S, S_Init, sizeof(S_Init));

	if (key == NULL || length <= 0 || length > MAX_KEY_LENGTH) {
		IsKeyed = false;
		return;
	}

	int j = 0;
	unsigned char const * key_ptr = (unsigned char const *)key;
	unsigned int * p_ptr = &P_Encrypt[0];
	for (int index = 0; index < ROUNDS+2; index++) {
		unsigned int data = 0;

		data = (data << CHAR_BIT) | key_ptr[j++ % length];
		data = (data << CHAR_BIT) | key_ptr[j++ % length];
		data = (data << CHAR_BIT) | key_ptr[j++ % length];
		data = (data << CHAR_BIT) | key_ptr[j++ % length];

		*p_ptr++ ^= data;
	}

	unsigned int left = 0x00000000L;
	unsigned int right = 0x00000000L;
	unsigned int * p_en = &P_Encrypt[0];
	for (int p_index = 0; p_index < ROUNDS+2; p_index += 2) {
		Sub_Key_Encrypt(left, right);

		*p_en++ = left;
		*p_en++ = right;

		P_Decrypt[ROUNDS + 1 - p_index] = left;
		P_Decrypt[ROUNDS - p_index] = right;
	}

	for (int sbox_index = 0; sbox_index < 4; sbox_index++) {
		for (int ss_index = 0; ss_index < UCHAR_MAX+1; ss_index += 2) {
			Sub_Key_Encrypt(left, right);
			bf_S[sbox_index][ss_index] = left;
			bf_S[sbox_index][ss_index + 1] = right;
		}
	}

	IsKeyed = true;
#endif
}

// FUNCTION: GAMEMD 0x00438000
int BlowfishEngine::Encrypt(void const * plaintext, int length, void * cyphertext)
{
#ifndef NO_BLOWFISH_DLL
	BlockCypher->Encrypt(length, plaintext, cyphertext);
	return(length);
#else
	if (plaintext == NULL || length <= 0) {
		return(0);
	}
	if (cyphertext == 0) cyphertext = (void *)plaintext;

	if (IsKeyed) {
		int blocks = length / BYTES_PER_BLOCK;

		for (int index = 0; index < blocks; index++) {
			Process_Block(plaintext, cyphertext, P_Encrypt);
			plaintext = ((char *)plaintext) + BYTES_PER_BLOCK;
			cyphertext = ((char *)cyphertext) + BYTES_PER_BLOCK;
		}
		int encrypted = blocks * BYTES_PER_BLOCK;

		if (encrypted < length) {
			memmove(cyphertext, plaintext, length - encrypted);
		}

		return(encrypted);
	}

	if (plaintext != cyphertext) {
		memmove(cyphertext, plaintext, length);
	}
	return(length);
#endif
}

// FUNCTION: GAMEMD 0x00438030
int BlowfishEngine::Decrypt(void const * cyphertext, int length, void * plaintext)
{
#ifndef NO_BLOWFISH_DLL
	BlockCypher->Decrypt(length, cyphertext, plaintext);
	return(length);
#else
	if (cyphertext == NULL || length <= 0) {
		return(0);
	}
	if (plaintext == 0) plaintext = (void *)cyphertext;

	if (IsKeyed) {
		int blocks = length / BYTES_PER_BLOCK;

		for (int index = 0; index < blocks; index++) {
			Process_Block(cyphertext, plaintext, P_Decrypt);
			cyphertext = ((char *)cyphertext) + BYTES_PER_BLOCK;
			plaintext = ((char *)plaintext) + BYTES_PER_BLOCK;
		}
		int encrypted = blocks * BYTES_PER_BLOCK;

		if (encrypted < length) {
			memmove(plaintext, cyphertext, length - encrypted);
		}

		return(encrypted);
	}

	if (plaintext != cyphertext) {
		memmove(plaintext, cyphertext, length);
	}
	return(length);
#endif
}

#ifdef NO_BLOWFISH_DLL

#include <cstdint>
#include "game/blowfish_tables.inl"

namespace {

std::uint32_t Read_Big_Endian(unsigned char const * bytes)
{
	return (std::uint32_t(bytes[0]) << 24) | (std::uint32_t(bytes[1]) << 16)
		| (std::uint32_t(bytes[2]) << 8) | bytes[3];
}

void Write_Big_Endian(unsigned char * bytes, std::uint32_t word)
{
	bytes[0] = static_cast<unsigned char>(word >> 24);
	bytes[1] = static_cast<unsigned char>(word >> 16);
	bytes[2] = static_cast<unsigned char>(word >> 8);
	bytes[3] = static_cast<unsigned char>(word);
}

std::uint32_t Round_Function(std::uint32_t word, unsigned int const (&boxes)[4][256])
{
	return ((boxes[0][word >> 24] + boxes[1][(word >> 16) & 0xff])
		^ boxes[2][(word >> 8) & 0xff]) + boxes[3][word & 0xff];
}

void Transform_Block(unsigned int & left, unsigned int & right, unsigned int const * keys,
	unsigned int const (&boxes)[4][256])
{
	// Pair successive rounds so the halves only need to swap at the end.
	for (int round = 0; round < 16; round += 2) {
		left ^= keys[round];
		right ^= Round_Function(left, boxes);
		right ^= keys[round + 1];
		left ^= Round_Function(right, boxes);
	}
	const auto final_left = right ^ keys[17];
	right = left ^ keys[16];
	left = final_left;
}

} // namespace

void BlowfishEngine::Process_Block(void const * source, void * destination, unsigned int const * keys)
{
	const auto * input = static_cast<unsigned char const *>(source);
	auto left = Read_Big_Endian(input);
	auto right = Read_Big_Endian(input + 4);
	Transform_Block(left, right, keys, bf_S);
	auto * output = static_cast<unsigned char *>(destination);
	Write_Big_Endian(output, left);
	Write_Big_Endian(output + 4, right);
}

void BlowfishEngine::Sub_Key_Encrypt(unsigned int & left, unsigned int & right)
{
	Transform_Block(left, right, P_Encrypt, bf_S);
}

#endif
