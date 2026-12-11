// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "persiststream.h"

namespace NativeSave {

template<class T>
HRESULT ReadSwizzledReference(IStream *stream, T *&destination)
{
	// A failed Read can still copy a prefix. Keep it out of the live slot.
	T *saved = nullptr;
	HRESULT result = Read_Exact(stream, &saved, sizeof(saved));
	if (FAILED(result)) return result;

	T *const previous = destination;
	destination = saved;
	try {
		result = Swizzler.Swizzle(static_cast<void **>(static_cast<void *>(&destination)));
	} catch (const std::bad_alloc &) {
		result = E_OUTOFMEMORY;
	}
	if (FAILED(result)) destination = previous;
	return result;
}

}
