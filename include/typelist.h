// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once

#include "random.h"
#include "vector.h"
#include "win.h"

#include <comdef.h>
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
#include "persiststream.h"
#endif

template<typename T>
class TypeList : public DynamicVectorClass<T>
{
		typedef DynamicVectorClass<T> BASECLASS;

		using BASECLASS::ActiveCount;

	public:
		using BASECLASS::Count;
		using BASECLASS::Add;

		TypeList(void) {}
		TypeList(const NoInitClass & x) : BASECLASS(x) {}
		TypeList(const TypeList & that) : BASECLASS(that) {}

		bool Is_In_List(T const & object) const;

		T const Pick(int index) const;
		T const & Random_Pick(Random2Class & rand) const;

#if defined(YR_MODERN_BUILD) && defined(_WIN64)
		HRESULT Load(IStream * stream);
		HRESULT Save(IStream * stream) const;
#else
		void Load(IStream * stream);
		void Save(IStream * stream) const;
#endif

	private:
		int Unused1;
};

template<typename T>
inline bool TypeList<T>::Is_In_List(T const & object) const
{
	for (int index = 0; index < ActiveCount; index++) {
		if ((*this)[index] == object) {
			return(true);
		}
	}
	return(false);
}


template<typename T>
inline T const TypeList<T>::Pick(int index) const
{
	return(*this)[(unsigned)index % (unsigned)Count()];
}


template<typename T>
inline T const & TypeList<T>::Random_Pick(Random2Class & rand) const
{
	return(*this)[rand((unsigned)0, (unsigned)Count()-1)];
}


template<typename T>
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
inline HRESULT TypeList<T>::Load(IStream * stream)
{
	new(this) TypeList<T>;
	int count;
	HRESULT result = Read_Object_Count(stream, count);
	if (FAILED(result)) return result;
	try { for (int index = 0; index < count; ++index) {
		T object;
		result = Read_Exact(stream, &object, sizeof(T));
		if (FAILED(result)) { this->Clear(); return result; }
		if (!Add(object)) { this->Clear(); return E_OUTOFMEMORY; }
	} } catch (const std::bad_alloc &) { this->Clear(); return E_OUTOFMEMORY; }
	return S_OK;
}
#else
inline void TypeList<T>::Load(IStream * stream)
{
	new(this) TypeList<T>;

	T object;

	int count;
	stream->Read(&count, sizeof(count), NULL);

	for (int index = 0; index < count; index++) {
		stream->Read(&object, sizeof(T), NULL);
		Add(object);
	}
}
#endif


template<typename T>
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
inline HRESULT TypeList<T>::Save(IStream * stream) const
{
	int count = Count();
	if (count < 0 || count > 1048576) return STG_E_INVALIDHEADER;
	HRESULT result = Write_Exact(stream, &count, sizeof(count));
	if (FAILED(result)) return result;
	for (int index = 0; index < count; ++index) {
		result = Write_Exact(stream, &(*this)[index], sizeof(T));
		if (FAILED(result)) return result;
	}
	return S_OK;
}
#else
inline void TypeList<T>::Save(IStream * stream) const
{
	int count = Count();
	stream->Write(&count, sizeof(count), NULL);

	for (int index = 0; index < count; index++) {
		stream->Write(&(*this)[index], sizeof(T), NULL);
	}
}
#endif
