// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class ShapeSet;
class CCINIClass;

// No default member initializers: the engine reconstructs types in place on load.
struct AresInsignia {
	struct Badge {
		char File[64];
		ShapeSet const *Image;
		int Frame;

		void Read(CCINIClass const &ini, const char *section, const char *fileKey, const char *frameKey);
		void Reload();
		int Resolve(ShapeSet const *&image, int fallback) const;
	};
	Badge Rookie, Veteran, Elite;
	bool OverrideVisibility, ShowEnemy;

	void Read(CCINIClass const &ini, const char *section);
	void Reload();
	bool Visible(bool defaultShow, bool observer) const
	{
		return observer || (OverrideVisibility ? ShowEnemy : defaultShow);
	}
};
