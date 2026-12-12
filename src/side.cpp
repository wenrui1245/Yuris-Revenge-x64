// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "geometry.h"
#include "_rules.h"
#include "globals.h"
#include "house.h"
#include "rules.h"
#include "side.h"
#include "crc.h"
#include "tracker.h"
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
#include "ccini.h"
#include "infatype.h"
#include "unittype.h"
#include "builtype.h"
#include "houstype.h"
#include "swizzle.h"
#endif

// SYNTHETIC: GAMEMD 0x006A4360 SYMBOL
// _$E2

// SYNTHETIC: GAMEMD 0x006A4390 SYMBOL
// _$E5

// SYNTHETIC: GAMEMD 0x006A43B0 SYMBOL
// _$E8

// SYNTHETIC: GAMEMD 0x006A43D0 SYMBOL
// _$E11

// SYNTHETIC: GAMEMD 0x006A43F0 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x006A4410 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x006A4430 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x006A4470 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x006A44A0 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x006A44D0 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x006A4500 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x006A4510 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x006A4530 SYMBOL
// _$E38

// FUNCTION: GAMEMD 0x006A4550
SideClass::SideClass(char const * ininame) :
	BASECLASS(ininame),
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	Houses(), Crew{}, Engineer{}, Technician{}, DefaultDisguise{}, SurvivorDivisor(-1), HunterSeeker(-1),
	BaseDefenses(), BaseDefenseCounts(), HasBaseDefenses(false), HasBaseDefenseCounts(false), EVATag{}, Drop{}
#else
	Houses()
#endif
{
	Create_ID();
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	UI = {};
#endif
	Sides.Add(this);
}

// FUNCTION: GAMEMD 0x006A4610
// FUNCTION: GAMEMD 0x006A4930
SideClass::~SideClass(void)
{
	Detach_This_From_All(this);
	Sides.Delete(this);
}

// FUNCTION: GAMEMD 0x006A46D0
SideType SideClass::From_Name(char const * name)
{
	for (int classid = 0; classid < Sides.Count(); classid++) {
		if (stricmp(Sides[classid]->Name(), name) == 0) {
			return((SideType)classid);
		}
	}

	return(SIDE_NONE);
}

// FUNCTION: GAMEMD 0x006A4710
void SideClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(Houses.Count());
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	crc(Crew.Value ? int(Crew.Value->HeapID) : -1);
	crc(Engineer.Value ? int(Engineer.Value->HeapID) : -1);
	crc(Technician.Value ? int(Technician.Value->HeapID) : -1);
	crc(DefaultDisguise.Value ? int(DefaultDisguise.Value->HeapID) : -1);
	crc(Crew.Specified); crc(Engineer.Specified); crc(Technician.Specified); crc(DefaultDisguise.Specified);
	crc(SurvivorDivisor); crc(HunterSeeker);
	Drop.CRC(crc);
	crc(HasBaseDefenses); crc(HasBaseDefenseCounts);
	for (int i = 0; i < BaseDefenses.Count(); ++i) crc(BaseDefenses[i] ? int(BaseDefenses[i]->HeapID) : -1);
	for (int i = 0; i < BaseDefenseCounts.Count(); ++i) crc(BaseDefenseCounts[i]);
#endif
}

// FUNCTION: GAMEMD 0x006A4740
HRESULT STDMETHODCALLTYPE SideClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_SideClass;
	return(S_OK);
}

// FUNCTION: GAMEMD 0x006A4780
HRESULT STDMETHODCALLTYPE SideClass::Load(IStream * stream)
{
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	Houses.Clear();
	BaseDefenses.Clear();
	BaseDefenseCounts.Clear();
	Drop.Clear();
#endif
	HRESULT result = BASECLASS::Load(stream);
	if (SUCCEEDED(result)) {
		new (this) SideClass(NoInitClass());

#if defined(YR_MODERN_BUILD) && defined(_WIN64)
		if (FAILED(result = Houses.Load(stream)) || FAILED(result = BaseDefenses.Load(stream)) ||
			FAILED(result = BaseDefenseCounts.Load(stream)) || FAILED(result = Drop.Load(stream))) return result;
		Swizzle_Pointer(&Crew.Value);
		Swizzle_Pointer(&Engineer.Value);
		Swizzle_Pointer(&Technician.Value);
		Swizzle_Pointer(&DefaultDisguise.Value);
		for (int i = 0; i < BaseDefenses.Count(); ++i) Swizzle_Pointer(&BaseDefenses[i]);
#else
		Houses.Load(stream);
#endif

		result = S_OK;
	}
	return(result);
}

// FUNCTION: GAMEMD 0x006A48A0
HRESULT STDMETHODCALLTYPE SideClass::Save(IStream * stream, BOOL cleardirty)
{
	HRESULT result = BASECLASS::Save(stream, cleardirty);
	if (SUCCEEDED(result)) {
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
		if (FAILED(result = Houses.Save(stream)) || FAILED(result = BaseDefenses.Save(stream)) ||
			FAILED(result = BaseDefenseCounts.Save(stream)) || FAILED(result = Drop.Save(stream))) return result;
#else
		Houses.Save(stream);
#endif

		result = S_OK;
	}
	return(result);
}

// FUNCTION: GAMEMD 0x006A4910
// SideClass::Fetch_Object_Size

// FUNCTION: GAMEMD 0x006A4920
// SideClass::Fetch_RTTI

#if defined(YR_MODERN_BUILD) && defined(_WIN64)
void SideClass::Personnel::Read(CCINIClass const &ini, char const *section, char const *key)
{
	char name[128];
	if (!ini.Get_String(section, key, "", name, sizeof(name))) return;
	const int id = InfantryTypeClass::From_Name(name);
	if (id < 0 && _stricmp(name, "<none>") && _stricmp(name, "none")) return;
	Value = id >= 0 && id < InfantryTypes.Count() ? InfantryTypes[id] : nullptr;
	Specified = true;
}

void SideClass::Read_Buildings(CCINIClass const &ini, char const *section, char const *key,
	TypeList<BuildingTypeClass const *> &out)
{
	char line[512];
	if (!ini.Get_String(section, key, "", line, sizeof(line))) return;
	out.Clear();
	char *context = nullptr;
	for (auto *name = strtok_s(line, ", \t", &context); name; name = strtok_s(nullptr, ", \t", &context)) {
		const int id = BuildingTypeClass::From_Name(name);
		if (id >= 0 && id < BuildingTypes.Count()) out.Add(BuildingTypes[id]);
	}
}

void SideClass::Read_Defaults(CCINIClass const &ini)
{
	if (!ini.Is_Present(Name())) return;
	Drop.Read(ini, Name());
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	UI.Read(ini, Name());
#endif
	if (ini.Is_Present(Name(), "EVA.Tag")) ini.Get_String(Name(), "EVA.Tag", "", EVATag, sizeof(EVATag));
	if (ini.Is_Present(Name(), "HunterSeeker")) {
		char name[128];
		ini.Get_String(Name(), "HunterSeeker", "", name, sizeof(name));
		HunterSeeker = UnitTypeClass::From_Name(name);
	}
	Crew.Read(ini, Name(), "Crew");
	Engineer.Read(ini, Name(), "Engineer");
	Technician.Read(ini, Name(), "Technician");
	DefaultDisguise.Read(ini, Name(), "DefaultDisguise");
	SurvivorDivisor = ini.Get_Int(Name(), "SurvivorDivisor", SurvivorDivisor);
	if (ini.Is_Present(Name(), "AI.BaseDefenses")) {
		Read_Buildings(ini, Name(), "AI.BaseDefenses", BaseDefenses);
		HasBaseDefenses = true;
	}
	if (ini.Is_Present(Name(), "AI.BaseDefenseCounts")) {
		BaseDefenseCounts = ini.Get_IntList(Name(), "AI.BaseDefenseCounts", BaseDefenseCounts);
		HasBaseDefenseCounts = true;
	}
}

void SideClass::Detach(AbstractClass const *target, bool all)
{
	BASECLASS::Detach(target, all);
	if (!all || !target) return;
	Drop.Detach(target);
	if (target->Fetch_RTTI() == RTTI_UNITTYPE && target->Fetch_Heap_ID() == HunterSeeker) HunterSeeker = -1;
	if (target == Crew.Value) Crew.Value = nullptr;
	if (target == Engineer.Value) Engineer.Value = nullptr;
	if (target == Technician.Value) Technician.Value = nullptr;
	if (target == DefaultDisguise.Value) DefaultDisguise.Value = nullptr;
	if (target->Fetch_RTTI() == RTTI_BUILDINGTYPE) {
		for (int i = BaseDefenses.Count() - 1; i >= 0; --i)
			if (BaseDefenses[i] == target) BaseDefenses.Delete_Index(i);
	}
}

SideClass const *HouseClass::Side_Defaults() const
{
	const int id = Class ? int(Class->Side) : -1;
	return id >= 0 && id < Sides.Count() ? Sides[id] : nullptr;
}

InfantryTypeClass const *HouseClass::Default_Crew() const
{
	const auto *side = Side_Defaults();
	if (side && side->Crew.Specified) return side->Crew.Value;
	return Class->Side == 1 ? Rule->SovietCrew : Class->Side == 2 ? Rule->ThirdCrew : Rule->AlliedCrew;
}

InfantryTypeClass const *HouseClass::Default_Engineer() const
{
	const auto *side = Side_Defaults();
	return side && side->Engineer.Specified ? side->Engineer.Value : Rule->Engineer;
}

InfantryTypeClass const *HouseClass::Default_Technician() const
{
	const auto *side = Side_Defaults();
	return side && side->Technician.Specified ? side->Technician.Value : Rule->Technician;
}

InfantryTypeClass const *HouseClass::Default_Disguise() const
{
	const auto *side = Side_Defaults();
	if (side && side->DefaultDisguise.Specified) return side->DefaultDisguise.Value;
	return Class->Side == 1 ? Rule->SovietDisguise : Class->Side == 2 ? Rule->ThirdDisguise : Rule->AlliedDisguise;
}

int HouseClass::Survivor_Divisor() const
{
	const auto *side = Side_Defaults();
	if (side && side->SurvivorDivisor >= 0) return side->SurvivorDivisor;
	return Class->Side == 1 ? Rule->SovietSurvivorDivisor :
		Class->Side == 2 ? Rule->ThirdSurvivorDivisor : Rule->AlliedSurvivorDivisor;
}

int HouseClass::Base_Defense_Count() const
{
	const auto *side = Side_Defaults();
	if (side && side->HasBaseDefenseCounts) return AI_Rule_Value(side->BaseDefenseCounts);
	return AI_Rule_Value(Class->Side == 1 ? Rule->SovietBaseDefenseCounts :
		Class->Side == 2 ? Rule->ThirdBaseDefenseCounts : Rule->AlliedBaseDefenseCounts);
}

TypeList<BuildingTypeClass const *> const &HouseClass::Base_Defenses() const
{
	const auto *side = Side_Defaults();
	if (side && side->HasBaseDefenses) return side->BaseDefenses;
	if (Class->Side == 1) return Rule->SovietBaseDefenses;
	if (Class->Side == 2) return Rule->ThirdBaseDefenses;
	return Rule->AlliedBaseDefenses;
}
#endif
