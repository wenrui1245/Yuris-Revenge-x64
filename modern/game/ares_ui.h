// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

class CCINIClass;
class ConvertClass;
class Surface;
class SHPStruct;

namespace AresUI {
// Plain storage so placement construction during load preserves the saved values.
using Name = char[128];
struct Side {
	int mix, yuri, gdi;
	bool hasColor;
	unsigned char red, green, blue;
	Name loading, message, dialog, dialogPal, banner, bannerPal;
	Name campaign, transition, animation, campaignPal, under, over;
	Name multiplayer, multiplayerPal, bars, win, lose;
	void Read(const CCINIClass& ini, const char* section);
	bool Bar(int index, Name& output) const;
};

struct Country {
	bool altFlag;
	Name screen, palette, title, special, brief, color, observer, flag;
	void Read(const CCINIClass& ini, const char* section);
};

struct Cameo {
	Name palette, pcx, veteran;
	void Read(const CCINIClass& ini, const char* section, bool special);
};

const Side& ForSide(int id);
const Side& Current();
const Country& ForCountry(int id);
int Style(int id);
bool Yuri(int id);
const char* Asset(const char* custom, const char* fallback, bool palette = false);
const char* Song(const char* custom, const char* fallback);
void ResetAssets();
void PrepareSide(int id);
SHPStruct* Banner();
ConvertClass* BannerColors();
ConvertClass* Palette(const char* name, ConvertClass* fallback);
const void* Shape(const char* name);
Surface* Picture(const char* name);
}
