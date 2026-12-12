// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
#include "game/ares_ui.h"
#endif
#include "rect.h"
#include "geometry.h"
#include <math.h>

// SYNTHETIC: GAMEMD 0x0063F4A0 SYMBOL
// _$E2

// SYNTHETIC: GAMEMD 0x0063F4C0 SYMBOL
// _$E5
// SYNTHETIC: GAMEMD 0x0063F4F0 SYMBOL
// _$E8
// SYNTHETIC: GAMEMD 0x0063F510 SYMBOL
// _$E11
// SYNTHETIC: GAMEMD 0x0063F530 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x0063F550 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x0063F570 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x0063F590 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x0063F5D0 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x0063F600 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x0063F630 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x0063F660 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x0063F670 SYMBOL
// _$E38
// SYNTHETIC: GAMEMD 0x0063F690 SYMBOL
// _$E41

#include "power.h"
#include "_convert.h"
#include "_map.h"
#include "_surface.h"
#include "building.h"
#include "builtype.h"
#include "data.h"
#include "draw.h"
#if defined(YR_X64_DX11)
#include "game/gpu_hud_shape.h"
#endif
#include "dsurface.h"
#include "globals.h"
#include "house.h"
#include "scenario.h"
#include "shapeset.h"
#include "surface.h"
#include "tooltip.h"
#include <stddef.h>
#include <wchar.h>
#include <windows.h>
#undef LoadString
#include "stringtable.h"

extern int DAT_00B0B504;
bool DAT_00AC4E78;
#include "_tooltip.h"
#include "cctooltip.h"


void const * PowerClass::PowerPipShape;

// FUNCTION: GAMEMD 0x0063F6B0
PowerClass::PowerClass(void) :
	BASECLASS(),
	IsToRedraw(false),
	FlashTimer(0),
	FlashCount(0),
	UpdateTimer(0),
	GreenPipCount(0),
	YellowPipCount(0),
	RedPipCount(0),
	HasChanged(0),
	RecordedDrain(-1),
	RecordedPower(-1)
{
}

// FUNCTION: GAMEMD 0x0063F730
void PowerClass::Init_Clear(void)
{
#if defined(YR_X64_DX11)
	YR::Display::Hide_Sidebar_Hud();
#endif
	BASECLASS::Init_Clear();
	RecordedDrain = -1;
	RecordedPower = -1;
	FlashTimer = 0;
	FlashCount = 0;
	UpdateTimer = 0;
	GreenPipCount = 0;
	YellowPipCount = 0;
	RedPipCount = 0;
	HasChanged = 0;
}

// FUNCTION: GAMEMD 0x0063F7B0
void PowerClass::One_Time(void)
{
	BASECLASS::One_Time();
}

#include "filesystem.h"

// FUNCTION: GAMEMD 0x0063F7C0
void PowerClass::Init_For_House(void)
{
	BASECLASS::Init_For_House();
	PowerPipShape = FileSystem::LoadWholeFileEx("POWERP.SHP", DAT_00AC4E78);
}

// FUNCTION: GAMEMD 0x0063F7E0
void PowerClass::DisposeOfArt(void)
{
#if defined(YR_X64_DX11)
	YR::Display::Hide_Sidebar_Hud();
#endif
	BASECLASS::DisposeOfArt();
	if (DAT_00AC4E78) {
		delete [] (char *)PowerPipShape;
		DAT_00AC4E78 = false;
	}
}

// FUNCTION: GAMEMD 0x0063F810
void PowerClass::Flash_Power(void)
{
	FlashCount = POWER_FLASH_COUNT;
	FlashTimer = POWER_FLASH_RATE;
}

// FUNCTION: GAMEMD 0x0063F850
int PowerClass::Desired_Power_Height(void)
{
	int max_pips = Max_Power_Height();
	int drain = 0;
	int power = 0;

	for (int i = 0; i < PlayerPtr->Buildings.Count(); i++) {
		BuildingClass * bptr = PlayerPtr->Buildings[i];
		drain += bptr->Class->Drain;
		power += bptr->Class->Power;
	}

	const int total_power = drain + power;
	const double empty_fraction = 400.0 / (total_power + 400.0);
	int empty_pips = empty_fraction * max_pips;
	empty_pips = MAX(empty_pips, 0);
	const int max_empty_pips = max_pips - 1;
	empty_pips = MIN(empty_pips, max_empty_pips);

	return(max_pips - empty_pips);
}

// FUNCTION: GAMEMD 0x0063F8F0
int PowerClass::Update_Delay(void)
{
	int desired_pips = Desired_Power_Height();

	int current_pips = GreenPipCount + YellowPipCount + RedPipCount;
	if (current_pips > desired_pips) {
		current_pips = desired_pips;
	}

	return((double)current_pips / (double)desired_pips * 5.0);
}

// FUNCTION: GAMEMD 0x0063F940
int PowerClass::Max_Power_Height(void)
{
	return((DAT_00B0B504 + 3) / 3);
}

// FUNCTION: GAMEMD 0x0063F960
int PowerClass::Desired_Levels(int & green, int & yellow, int & red)
{
	int max_pips = Max_Power_Height();
	int desired_pips = Desired_Power_Height();

	double power_delta = PlayerPtr->Power_Output() - PlayerPtr->Power_Drain();

	double green_power = 0.0;
	double yellow_power = 100.0;

	if (power_delta < 0.0) {
		yellow_power = 0.0;
		green_power = 0.0;
	} else {
		if (power_delta < 100.0) {
			yellow_power = power_delta;
		}
		green_power = power_delta - yellow_power;
	}

	double red_fraction = 1.0;
	double green_fraction = 0.0;
	double yellow_fraction = 0.0;

	double total_power = PlayerPtr->Power_Drain() + yellow_power + green_power;

	if (total_power > 0.0) {
		red_fraction = PlayerPtr->Power_Drain() / total_power;
		green_fraction = green_power / total_power;
		yellow_fraction = yellow_power / total_power;
	}

	red = desired_pips * red_fraction;
	yellow = desired_pips * yellow_fraction;
	green = desired_pips * green_fraction;

	red += (desired_pips * green_fraction - green) + (desired_pips * yellow_fraction - yellow) + (desired_pips * red_fraction - red) + 0.01;

	return(max_pips);
}

#if defined(YR_X64_DX11)
static inline void Draw_Power_Pip(ShapeSet const *shape, int frame, const Point2D& point, const Rect& clip, bool defer)
{
	if (defer && YR::Display::Try_Queue_Sidebar_Pip(*SidebarSurface, *SidebarDrawer, shape, frame, point, clip)) {
		SidebarDrawer->Set_Remap(NULL);
		return;
	}
	Draw_Shape(*SidebarSurface, *SidebarDrawer, shape, frame, point, clip, SHAPE_WIN_REL);
}

#endif
// FUNCTION: GAMEMD 0x0063FB20
void PowerClass::Draw_It(bool complete)
{
	if (complete || IsToRedraw) {
		if (Map.IsSidebarActive) {
			IsToRedraw = false;
			SidebarClass::IsToBlitSidebar = true;

#if defined(YR_MODERN_BUILD) && defined(_WIN64)
			int side = AresUI::Style(Scen->PlayerSideIndex);
#else
			int side = Scen->PlayerSideIndex;
#endif
			int x;
			if (side == 0) {
				x = 5;
			} else if (side == 1) {
				x = 0;
			} else if (side == 2) {
				x = 0;
			} else {
				x = 0;
			}
			side = Scen->PlayerSideIndex;
			int yoff;
			if (side == 0) {
				yoff = 69;
			} else if (side == 1) {
				yoff = 69;
			} else {
				yoff = 69;
			}
			int y = SidebarRect.Y + yoff;
			Rect rect = SidebarSurface->Get_Rect();
#if defined(YR_X64_DX11)
			ShapeSet const *shape = (ShapeSet const *)PowerPipShape;
			// The HUD resolves overlapping map writes locally. Keep pips over
			// the retained background even on a forced tactical redraw.
			const bool defer = YR::Display::Can_Queue_Sidebar(*SidebarSurface);
			if (defer) YR::Display::Begin_Sidebar_Pips(*SidebarSurface);
#endif

			int num = Max_Power_Height() - RedPipCount - YellowPipCount - GreenPipCount;

			int index;
			for (index = 0; index < num; index++) {
#if defined(YR_X64_DX11)
				Draw_Power_Pip(shape, POWER_PIP_EMPTY, Point2D(x, y), rect, defer);
#else
				Draw_Shape(*SidebarSurface, *SidebarDrawer, (ShapeSet const *)PowerPipShape, POWER_PIP_EMPTY, Point2D(x, y), rect, SHAPE_WIN_REL);
#endif
				y += POWER_PIP_HEIGHT;
			}

			index = 0;
			if (FlashCount > 0) {
				if ((FlashCount % 2) == 0) {
#if defined(YR_X64_DX11)
					Draw_Power_Pip(shape, POWER_PIP_WHITE, Point2D(x, y), rect, defer);
#else
					Draw_Shape(*SidebarSurface, *SidebarDrawer, (ShapeSet const *)PowerPipShape, POWER_PIP_WHITE, Point2D(x, y), rect, SHAPE_WIN_REL);
#endif
					y += POWER_PIP_HEIGHT;
					index++;
				}
			}

			if (GreenPipCount > 0) {
				while (index < GreenPipCount) {
#if defined(YR_X64_DX11)
					Draw_Power_Pip(shape, POWER_PIP_GREEN, Point2D(x, y), rect, defer);
#else
					Draw_Shape(*SidebarSurface, *SidebarDrawer, (ShapeSet const *)PowerPipShape, POWER_PIP_GREEN, Point2D(x, y), rect, SHAPE_WIN_REL);
#endif
					y += POWER_PIP_HEIGHT;
					index++;
				}
				index = 0;
			}

			if (YellowPipCount > 0) {
				while (index < YellowPipCount) {
#if defined(YR_X64_DX11)
					Draw_Power_Pip(shape, POWER_PIP_YELLOW, Point2D(x, y), rect, defer);
#else
					Draw_Shape(*SidebarSurface, *SidebarDrawer, (ShapeSet const *)PowerPipShape, POWER_PIP_YELLOW, Point2D(x, y), rect, SHAPE_WIN_REL);
#endif
					y += POWER_PIP_HEIGHT;
					index++;
				}
				index = 0;
			}

			if (RedPipCount > 0) {
				while (index < RedPipCount) {
#if defined(YR_X64_DX11)
					Draw_Power_Pip(shape, POWER_PIP_RED, Point2D(x, y), rect, defer);
#else
					Draw_Shape(*SidebarSurface, *SidebarDrawer, (ShapeSet const *)PowerPipShape, POWER_PIP_RED, Point2D(x, y), rect, SHAPE_WIN_REL);
#endif
					y += POWER_PIP_HEIGHT;
					index++;
				}
				index = 0;
			}
		}
	}

	BASECLASS::Draw_It(complete);
}

// FUNCTION: GAMEMD 0x0063FDC0
void PowerClass::Remove_Pip(void)
{
	int green;
	int red;
	int yellow;

	Desired_Levels(green, yellow, red);

	if (GreenPipCount > green) {
		GreenPipCount--;
	} else if (RedPipCount > red) {
		RedPipCount--;
	} else if (YellowPipCount > yellow) {
		YellowPipCount--;
	}
}

// FUNCTION: GAMEMD 0x0063FE30
void PowerClass::Add_Pip(void)
{
	int green;
	int red;
	int yellow;

	Desired_Levels(green, yellow, red);

	if (RedPipCount < red) {
		RedPipCount++;
	} else if (GreenPipCount < green) {
		GreenPipCount++;
	} else if (YellowPipCount < yellow) {
		YellowPipCount++;
	}
}

// FUNCTION: GAMEMD 0x0063FEA0
void PowerClass::AI(KeyNumType & input, Point2D const & xy)
{
	if (Map.IsSidebarActive) {

		if (!HasChanged && FlashCount > 0) {
			if (FlashTimer == 0) {
				IsToRedraw = true;
				FlashCount--;
				Map.SidebarClass::IsToRedraw = true;
				Map.Flag_To_Redraw();
				FlashTimer = POWER_FLASH_RATE;
			}
		}

		if (PlayerPtr->Power_Drain() != RecordedDrain || PlayerPtr->Power_Output() != RecordedPower || HasChanged) {

			IsToRedraw = true;
			Map.SidebarClass::IsToRedraw = true;
			Map.Flag_To_Redraw();

			if (PlayerPtr->Power_Drain() != RecordedDrain || PlayerPtr->Power_Output() != RecordedPower) {
				HasChanged = true;
				Flash_Power();
			}

			RecordedDrain = PlayerPtr->Power_Drain();
			RecordedPower = PlayerPtr->Power_Output();

			int green, yellow, red;
			Desired_Levels(green, yellow, red);

			if (UpdateTimer == 0) {
				HasChanged = false;

				if (RedPipCount != red) {
					HasChanged = true;

					if (RedPipCount > red) {
						RedPipCount--;
						Add_Pip();
					} else {
						RedPipCount++;
						Remove_Pip();
					}
				} else if (GreenPipCount != green) {
					HasChanged = true;

					if (GreenPipCount > green) {
						GreenPipCount--;
						Add_Pip();
					} else {
						GreenPipCount++;
						Remove_Pip();
					}
				} else if (YellowPipCount != yellow) {
					HasChanged = true;

					if (YellowPipCount > yellow) {
						YellowPipCount--;
						Add_Pip();
					} else {
						YellowPipCount++;
						Remove_Pip();
					}
				}

				if (HasChanged) {
					UpdateTimer = Update_Delay();
				}
			}
		}
	}

	BASECLASS::AI(input, xy);
}

// FUNCTION: GAMEMD 0x006403A0
void PowerClass::Reposition_Sidebar(void)
{
	BASECLASS::Reposition_Sidebar();

	if (ToolTips != NULL) {
		ToolTip tt;
		tt.ID = GADGET_POWER;
		tt.Text = TXT_NONE;
		int x = 0;
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
		if (AresUI::Style(Scen->PlayerSideIndex) == 0) {
#else
		if (Scen->PlayerSideIndex == 0) {
#endif
			x = 5;
		}
		tt.Region.X = SidebarRect.X + x;
		int side = Scen->PlayerSideIndex;
		int yoff;
		if (side == 0) {
			yoff = 69;
		} else if (side == 1) {
			yoff = 69;
		} else {
			yoff = 69;
		}
		tt.Region.Y = SidebarRect.Y + yoff;
		tt.Region.Width = 8;
		tt.Region.Height = DAT_00B0B504;
		ToolTips->Remove(tt.ID);
		ToolTips->Add(&tt);
	}
}

// FUNCTION: GAMEMD 0x00640450
char const * PowerClass::Help_Text(int id)
{
	static wchar_t _str[128];

	if (id == GADGET_POWER) {
		swprintf(_str, StringTable::LoadString("TXT_POWER_DRAIN", NULL, "D:\\ra2mdpost\\Power.CPP", 670), PlayerPtr->Power, PlayerPtr->Drain);
		return((char const *)_str);
	}

	return(BASECLASS::Help_Text(id));
}

// SYNTHETIC: GAMEMD 0x006404B0
// ??_GPowerClass@@UAEPAXI@Z
