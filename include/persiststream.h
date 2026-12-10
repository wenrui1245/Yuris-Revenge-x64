// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "swizzle.h"

inline HRESULT Read_Exact(IStream *stream, void *buffer, ULONG size)
{
	if (!stream || (!buffer && size)) return E_POINTER;
	ULONG read = 0;
	HRESULT result = stream->Read(buffer, size, &read);
	return FAILED(result) ? result : (read == size ? S_OK : STG_E_READFAULT);
}

inline HRESULT Write_Exact(IStream *stream, const void *buffer, ULONG size)
{
	if (!stream || (!buffer && size)) return E_POINTER;
	ULONG written = 0;
	HRESULT result = stream->Write(buffer, size, &written);
	return FAILED(result) ? result : (written == size ? S_OK : STG_E_WRITEFAULT);
}

inline HRESULT Read_Object_Count(IStream *stream, int &count)
{
	count = 0;
	HRESULT result = Read_Exact(stream, &count, sizeof(count));
	if (FAILED(result)) return result;
	return count >= 0 && count <= 1048576 ? S_OK : STG_E_INVALIDHEADER;
}

template<class T>
HRESULT Load_Reference_Vector(IStream *stream, DynamicVectorClass<T*> &list)
{
	list.Clear();
	int count;
	HRESULT result = Read_Object_Count(stream, count);
	if (FAILED(result)) return result;
	for (int i = 0; i < count; ++i) {
		T *pointer;
		result = Read_Exact(stream, &pointer, sizeof(pointer));
		if (FAILED(result)) return result;
		if (!list.Add(pointer)) return E_OUTOFMEMORY;
	}
	// Queue slots only after growth has finished and their addresses are stable.
	for (int i = 0; i < list.Count(); ++i) {
		result = Swizzler.Swizzle(reinterpret_cast<void **>(&list[i]));
		if (FAILED(result)) return result;
	}
	return S_OK;
}

class SwizzleLoadScope
{
public:
	SwizzleLoadScope() { Swizzler.Discard(); }
	~SwizzleLoadScope() { Swizzler.Discard(); }
	SwizzleLoadScope(const SwizzleLoadScope &) = delete;
	SwizzleLoadScope &operator=(const SwizzleLoadScope &) = delete;
};
