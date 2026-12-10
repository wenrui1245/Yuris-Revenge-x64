// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "lcwstraw.h"
#include "assert.h"
#include "lcw.h"
#include <cstring>

#ifdef YR_MODERN_BUILD
#include "lcw_codec.h"
#endif

// FUNCTION: GAMEMD 0x005523E0
LCWStraw::LCWStraw(CompControl control, int blocksize) :
		Control(control),
		Counter(0),
		Buffer(NULL),
		Buffer2(NULL),
		BlockSize(blocksize)
{
#ifdef YR_MODERN_BUILD
	SafetyMargin = static_cast<int>(LCW::EncodedCapacity(BlockSize) - BlockSize);
	Buffer = new char[BlockSize];
	Buffer2 = new char[BlockSize + SafetyMargin + sizeof(BlockHeader)];
#else
	SafetyMargin = BlockSize/128+1;
	Buffer = new char[BlockSize+SafetyMargin];
	if (control == COMPRESS) {
		Buffer2 = new char[BlockSize+SafetyMargin];
	}
#endif
}

// FUNCTION: GAMEMD 0x00552450
LCWStraw::~LCWStraw(void)
{
	delete [] Buffer;
	Buffer = NULL;

	delete [] Buffer2;
	Buffer2 = NULL;
}

// FUNCTION: GAMEMD 0x00552490
int LCWStraw::Get(void * destbuf, int slen)
{
	int total = 0;

	if (destbuf == NULL || slen < 1) {
		return(0);
	}

	while (slen > 0) {

		if (Counter > 0) {
			int len = (slen < Counter) ? slen : Counter;
			if (Control == DECOMPRESS) {
				memmove(destbuf, &Buffer[BlockHeader.UncompCount-Counter], len);
			} else {
				memmove(destbuf, &Buffer2[(BlockHeader.CompCount+sizeof(BlockHeader))-Counter], len);
			}
			destbuf = ((char *)destbuf) + len;
			slen -= len;
			Counter -= len;
			total += len;
		}
		if (slen == 0) break;

		if (Control == DECOMPRESS) {
			int incount = BASECLASS::Get(&BlockHeader, sizeof(BlockHeader));
			if (incount != sizeof(BlockHeader)) break;

#ifdef YR_MODERN_BUILD
			if (BlockHeader.CompCount == 0 || BlockHeader.CompCount == 0xffff
				|| BlockHeader.CompCount > BlockSize + SafetyMargin || BlockHeader.UncompCount > BlockSize) break;
			void* ptr = Buffer2;
#else
			void * ptr = &Buffer[(BlockSize+SafetyMargin) - BlockHeader.CompCount];
#endif
			incount = BASECLASS::Get(ptr, BlockHeader.CompCount);
			if (incount != BlockHeader.CompCount) break;

#ifdef YR_MODERN_BUILD
			if (LCW::Decode({static_cast<const std::uint8_t*>(ptr), BlockHeader.CompCount},
				{reinterpret_cast<std::uint8_t*>(Buffer), BlockHeader.UncompCount}) != BlockHeader.UncompCount) break;
#else
			LCW_Uncomp(ptr, Buffer);
#endif
			Counter = BlockHeader.UncompCount;
		} else {
			BlockHeader.UncompCount = (unsigned short)BASECLASS::Get(Buffer, BlockSize);
			if (BlockHeader.UncompCount == 0) break;
			BlockHeader.CompCount = (unsigned short)LCW_Comp(Buffer, &Buffer2[sizeof(BlockHeader)], BlockHeader.UncompCount);
			memmove(Buffer2, &BlockHeader, sizeof(BlockHeader));
			Counter = BlockHeader.CompCount+sizeof(BlockHeader);
		}
	}

	return(total);
}

// SYNTHETIC: GAMEMD 0x005525F0
// ??_GLCWStraw@@UAEPAXI@Z
