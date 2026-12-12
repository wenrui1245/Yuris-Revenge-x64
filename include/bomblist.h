// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "vector.h"

struct IStream;
class AbstractClass;
class BombClass;
class ObjectClass;
class TechnoClass;
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
class WeaponTypeClass;
#endif

class BombListClass
{
	public:
		BombListClass(void) : UpdateDelay(100) {}
		~BombListClass(void) {Clear();}

		void Update(void);
		void FUN_00438E60(void);
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
		void Plant(TechnoClass * source, ObjectClass * target, WeaponTypeClass const *weapon = nullptr);
#else
		void Plant(TechnoClass * source, ObjectClass * target);
#endif
		void AddDetector(TechnoClass * detector);
		void RemoveDetector(TechnoClass * detector);
		void PointerGotInvalid(AbstractClass * target);
		void Add_Bomb(BombClass * bomb);
		void Clear(void);
		HRESULT Save(IStream * stream);
		HRESULT Load(IStream * stream);

		DynamicVectorClass<BombClass *> Bombs;
		DynamicVectorClass<TechnoClass *> Detectors;
		int UpdateDelay;
};

extern BombListClass BombListInstance;
