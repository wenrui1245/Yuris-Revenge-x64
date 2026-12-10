// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once

#include "gadget.h"

class SoundControlsClass
{
	enum SoundControlsClassEnums {
		VOLUME_LEVELS=10
	};

	public:
		SoundControlsClass(void) {}
		void Dialog(void);

#if defined(YR_MODERN_BUILD) && defined(_WIN64)
		static INT_PTR CALLBACK Sound_Option_Dialog_Func(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
#else
		static BOOL CALLBACK Sound_Option_Dialog_Func(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
#endif
};
