// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

#include <cstring>


/// Names derived from AbilityName

enum AbilityType {
	ABILITY_NONE = -1,

	ABILITY_FASTER,
	ABILITY_STRONGER,
	ABILITY_FIREPOWER,
	ABILITY_SCATTER,
	ABILITY_ROF,
	ABILITY_SIGHT,
	ABILITY_CLOAK,
	ABILITY_TIBERIUM_PROOF,
	ABILITY_VEIN_PROOF,
	ABILITY_SELF_HEAL,
	ABILITY_EXPLODES,
	ABILITY_RADAR_INVISIBLE,
	ABILITY_SENSORS,
	ABILITY_FEARLESS,
	ABILITY_C4,
	ABILITY_TIBERIUM_HEAL,
	ABILITY_GUARD_AREA,
	ABILITY_CRUSHER,
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	ABILITY_EMP_IMMUNE,
	ABILITY_PROTECTED_DRIVER,
	ABILITY_RAD_IMMUNE,
	ABILITY_UNWARPABLE,
	ABILITY_POISON_IMMUNE,
	ABILITY_PSIONIC_WEAPON_IMMUNE,
	ABILITY_PSIONICS_IMMUNE,
#endif

	ABILITY_COUNT,
	ABILITY_FIRST = 0
};


class NoInitClass;

struct AbilityFlagsType {
	public:
		AbilityFlagsType()
		{
			/// Init all flags to false.
			for (int type = ABILITY_FIRST; type < ABILITY_COUNT; type++) {
				AbilitiesFlag[type] = false;
			}
		}

		AbilityFlagsType(NoInitClass const & x) {}

		~AbilityFlagsType(void) {}

		AbilityFlagsType operator=(AbilityFlagsType const & that);

		bool const & operator[](AbilityType type) const { return(AbilitiesFlag[type]); }
		bool & operator[](AbilityType type) { return(AbilitiesFlag[type]); }

	private:
		// Veterans and elites each have a separate set of ability flags.
		bool AbilitiesFlag[ABILITY_COUNT];
};
