// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

#include "ccini.h"
#include "typelist.h"
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
#include "game/rule_diagnostics.h"
#include <type_traits>
class WeaponTypeClass;
class WarheadTypeClass;
class BulletTypeClass;
class UnitTypeClass;
class InfantryTypeClass;
class AircraftTypeClass;
class BuildingTypeClass;
#endif

class CCINIClass;

template<class T>
T * TFind_Or_Make(char const * name, DynamicVectorClass<T *> const & vector)
{
	if (strcmpi("<none>", name) == 0) {
		return(NULL);
	}

	if (strcmpi("none", name) == 0) {
		return(NULL);
	}

	for (int index = 0; index < vector.Count(); index++) {
		if (stricmp((const char *)vector[index]->IniName, name) == 0) {
			return(vector[index]);
		}
	}
	return(new T(name));
}


template<class T>
TypeList<T const *> TGet_TypeList(CCINIClass const & ini, char const * section, char const * entry, TypeList<T const *> const & defvalue)
{
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	char buffer[INIClass::MAX_LINE_LENGTH];
#else
	char buffer[128];
#endif

	if (ini.Get_String(section, entry, "", buffer, sizeof(buffer)) != 0) {
		TypeList<T const *> list;

		const char * token = strtok(buffer, ",");

		while (token && *token) {
			T const * ptr = T::Find_Or_Make(token);

			if (ptr != NULL) {
				list.Add(ptr);
			}

			token = strtok(NULL, ",");
		}
		return(list);
	}

	return(defvalue);
}


template<class T>
T * TGet_Class(CCINIClass const & ini, char const * section, char const * entry, T * defvalue)
{
	char buffer[128];

	if (ini.Get_String(section, entry, "", buffer, sizeof(buffer)) != 0) {
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
		// Find_Or_Make can create a placeholder for a typo. Only check
		// rules-defined objects, never animations or other art-only names.
		auto* resolved = T::Find_Or_Make(buffer);
		using Type = std::remove_const_t<T>;
		if constexpr (std::is_same_v<Type,WeaponTypeClass> || std::is_same_v<Type,WarheadTypeClass> ||
			std::is_same_v<Type,BulletTypeClass> || std::is_same_v<Type,UnitTypeClass> ||
			std::is_same_v<Type,InfantryTypeClass> || std::is_same_v<Type,AircraftTypeClass> ||
			std::is_same_v<Type,BuildingTypeClass>) {
			if (resolved && YR::RuleDiagnostics::reading == &ini)
				YR::RuleDiagnostics::Definition(ini,section,entry,buffer,resolved->Name());
		}
		return resolved;
#else
		return(T::Find_Or_Make(buffer));
#endif
	}

	return(defvalue);
}


template<class T>
bool TPut_Class(CCINIClass & ini, char const * section, char const * entry, T const * value)
{
	return(ini.Put_String(section, entry, value->Name()));
}
