// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cmath>

namespace AresEngineer {
enum class Result { Capture, Damage, Denied };

inline Result Decide(bool enabled, bool exempt, double health, float threshold, float damage)
{
	// Rules percentages are floats. Compare at the same precision at exact boundaries.
	if (!enabled || exempt || static_cast<float>(health) <= threshold) return Result::Capture;
	return damage > 0 ? Result::Damage : Result::Denied;
}

inline int Damage(int strength, float fraction)
{
	if (!(fraction > 0) || strength <= 0) return 0;
	if (fraction >= 1) return strength;
	return static_cast<int>(std::ceil(strength * fraction));
}
}
