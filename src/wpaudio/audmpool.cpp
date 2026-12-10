// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#include "audmem.h"
#include <stddef.h>

// FUNCTION: GAMEMD 0x004074D0
AudioMemoryPool * __fastcall MemoryPoolCreate(unsigned items, unsigned size)
{
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	// Each free-list header must stay naturally aligned, even for odd payload sizes.
	const size_t alignment = alignof(MemoryItem);
	const size_t stride = (static_cast<size_t>(size) + sizeof(MemoryItem) + alignment - 1) & ~(alignment - 1);
	if (!items || items > (static_cast<size_t>(-1) - sizeof(AudioMemoryPool)) / stride) {
		return NULL;
	}
	size_t poolsize;
#else
	unsigned poolsize;
#endif
	AudioMemoryPool * pool;
	MemoryItem * item;
	unsigned i;

#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	poolsize = items * stride + sizeof(AudioMemoryPool);
#else
	poolsize = items * (size + sizeof(MemoryItem)) + sizeof(AudioMemoryPool);
#endif

	if ((pool = (AudioMemoryPool *)operator new(poolsize))) {
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
		item = reinterpret_cast<MemoryItem *>(pool + 1);
#else
		item = (MemoryItem *)((unsigned)pool + (unsigned)sizeof(AudioMemoryPool));
#endif

		pool->next = item;

		for (i = 0; i < items - 1; i++) {
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
			item->next = reinterpret_cast<MemoryItem *>(reinterpret_cast<unsigned char *>(item) + stride);
#else
			item->next = (MemoryItem *)((unsigned)item + (unsigned)(sizeof(MemoryItem) + size));
#endif
			item = item->next;
		}

		item->next = NULL;
	}

	return pool;
}

// FUNCTION: GAMEMD 0x00407510
void __fastcall MemoryPoolDestroy(AudioMemoryPool * pool)
{
	operator delete(pool);
}

// FUNCTION: GAMEMD 0x00407520
void * __fastcall MemoryPoolGetItem(AudioMemoryPool * pool)
{
	MemoryItem * item = NULL;

	if (!(item = pool->next)) {
		return NULL;
	}

	pool->next = item->next;

#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	return item + 1;
#else
	return (void *)((unsigned)item + (unsigned)sizeof(MemoryItem));
#endif
}

// FUNCTION: GAMEMD 0x00407530
void __fastcall MemoryPoolReturnItem(AudioMemoryPool * pool, void * item)
{
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	MemoryItem * mi = static_cast<MemoryItem *>(item) - 1;
#else
	MemoryItem * mi = (MemoryItem *)((unsigned)item - (unsigned)sizeof(MemoryItem));
#endif

	mi->next = pool->next;
	pool->next = mi;
}

// FUNCTION: GAMEMD 0x00407540
int __fastcall MemoryPoolCount(AudioMemoryPool * pool)
{
	MemoryItem * item;
	int count = 0;

	item = pool->next;
	while (item) {
		count++;
		item = item->next;
	}
	return count;
}
