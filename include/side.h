// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once

#include "abstype.h"
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
#include "game/ares_ui.h"
#endif
#include "typelist.h"

#include "side.hh"

#if defined(YR_MODERN_BUILD) && defined(_WIN64)
#include "game/ares_drop.h"
class BuildingTypeClass;
class InfantryTypeClass;
class CCINIClass;
#endif
EXTERN_C const CLSID CLSID_SideClass;

class SideClass : public AbstractTypeClass
{
		typedef AbstractTypeClass BASECLASS;

	public:
		SideClass(char const * ininame = NULL);
		SideClass(NoInitClass const & x) : BASECLASS(x) {};
		virtual ~SideClass() override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;
		virtual HRESULT STDMETHODCALLTYPE Load(IStream * stream) override;
		virtual HRESULT STDMETHODCALLTYPE Save(IStream * stream, BOOL cleardirty) override;

		virtual int Fetch_Object_Size(void) const override {return(sizeof(*this));}
		virtual RTTIType Fetch_RTTI(void) const override {return(RTTI_SIDE);}
		virtual void Compute_CRC(CRCEngine &) const override;

		static SideType From_Name(char const * name);

		static DynamicVectorClass<SideClass *> Array;

	public:

		TypeList<int> Houses;
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
		struct Personnel {
			InfantryTypeClass const *Value;
			bool Specified;
			void Read(CCINIClass const &ini, char const *section, char const *key);
		};
		Personnel Crew, Engineer, Technician, DefaultDisguise;
		int SurvivorDivisor;
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
		AresUI::Side UI;
		int HunterSeeker;
#endif
		TypeList<BuildingTypeClass const *> BaseDefenses;
		TypeList<int> BaseDefenseCounts;
		bool HasBaseDefenses, HasBaseDefenseCounts;
		char EVATag[64];
		AresDrop::Defaults Drop;

		void Read_Defaults(CCINIClass const &ini);
		static void Read_Buildings(CCINIClass const &ini, char const *section, char const *key,
			TypeList<BuildingTypeClass const *> &out);
		void Detach(AbstractClass const *target, bool all = true) override;
#endif
};
