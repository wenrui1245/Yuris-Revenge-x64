// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#define INCLUDE_COM
#include "always.h"
#include "globals.h"
#include "geometry.h"
#include "campaign.h"
#include "assert.h"
#include "ccini.h"
#include "crc.h"
#include "noinit.h"
#include "sun.h"
#include "tracker.h"
#include "vector.h"

void __fastcall FUN_00735060(wchar_t * dest, char const * source, int limit);
extern wchar_t DAT_00887734[];
extern char DAT_00889F64[];

// SYNTHETIC: GAMEMD 0x0046C970 SYMBOL
// _$E2
// SYNTHETIC: GAMEMD 0x0046C9A0 SYMBOL
// _$E5
// SYNTHETIC: GAMEMD 0x0046C9C0 SYMBOL
// _$E8
// SYNTHETIC: GAMEMD 0x0046C9E0 SYMBOL
// _$E11
// SYNTHETIC: GAMEMD 0x0046CA00 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x0046CA20 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x0046CA40 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x0046CA80 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x0046CAB0 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x0046CAE0 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x0046CB10 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x0046CB20 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x0046CB40 SYMBOL
// _$E38

// FUNCTION: GAMEMD 0x0046CB60
CampaignClass::CampaignClass(char const * name) :
	BASECLASS(name),
	CDNumber(-1),
	FinalMovie(VQ_NONE)
{
	Campaigns.Add(this);

	ScenarioName[0] = '\0';
	wcscpy(Description, DAT_00887734);
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
	DebugOnly = false;
	Summary[0] = HoverSound[0] = 0;
#endif
}

// FUNCTION: GAMEMD 0x0046CC10
CampaignClass::~CampaignClass(void)
{
	Detach_This_From_All(this, true);
	Campaigns.Delete(this);
}

// FUNCTION: GAMEMD 0x0046CC90
CampaignType CampaignClass::From_Name(char const * name)
{
	for (int index = 0; index < Campaigns.Count(); index++) {
		CampaignClass * ptr = Campaigns[index];
		if (stricmp(ptr->IniName, name) == 0) {
			return(CampaignType(index));
		}
	}
	return(CAMPAIGN_NONE);
}

// FUNCTION: GAMEMD 0x0046CCD0
bool CampaignClass::Read_INI(CCINIClass & ini)
{
	ini.Reset();
	if (BASECLASS::Read_INI(ini)) {
		CDNumber = ini.Get_Int(IniName, "CD", CDNumber);
		FinalMovie = ini.Get_VQType(IniName, "FinalMovie", FinalMovie);
		ini.Get_String(IniName, "Scenario", ScenarioName, ScenarioName, sizeof(ScenarioName));
		strupr(ScenarioName);
#if defined(YR_MODERN_BUILD) && defined(_WIN64)
		DebugOnly = ini.Get_Bool(IniName, "DebugOnly", DebugOnly);
		ini.Get_String(IniName, "Summary", "", Summary, sizeof(Summary));
		ini.Get_String(IniName, "HoverSound", "", HoverSound, sizeof(HoverSound));
		ini.ReadStringtableEntry(IniName, "Description", Description, sizeof(Description) / sizeof(Description[0]));
#else
		if (!ini.Get_Bool(IniName, "DebugOnly", false)) {
			ini.ReadStringtableEntry(IniName, "Description", Description, sizeof(Description) / sizeof(Description[0]));
		} else {
			char buffer[1024];
			ini.Get_String(IniName, "Description", NULL, buffer, sizeof(buffer));
			strcat(buffer, " - for debug/testing");
			FUN_00735060(Description, buffer, -1);
		}
#endif
		return(true);
	}
	return(false);
}

#if defined(YR_MODERN_BUILD) && defined(_WIN64)
void CampaignSelection::Read(CCINIClass &ini)
{
	constexpr auto section = "UISettings";
	List = ini.Get_Bool(section, "CampaignList", false);
	ShowDebug = ini.Get_Bool(section, "ShowDebugCampaigns", false);
	ShowSummary = ini.Get_Bool(section, "ShowSummary", true);
	Rows = ini.Get_Int(section, "CampaignListSize", 7);
	const int maximum = ShowSummary ? 14 : 18;
	if (Rows < 3) Rows = 3;
	if (Rows > maximum) Rows = maximum;
	static const char *defaults[] = { "ALL1", "SOV1", "TUT1", "no" };
	static const char* images[] = { "fsalg.shp", "fsslg.shp", "", "fsslg.shp" };
	static const char* palettes[] = { "fsalg.pal", "fsslg.pal", "fsbclg.pal", "" };
	static const char* labels[] = { "STT:AlliedCampaignIcon", "STT:SovietCampaignIcon", "STT:CampaignAnimTutorial", "" };
	Count = 0;
	// Read each slot once per dialog, keeping duplicate battles independent.
	for (int i = 0; i < 4; ++i) {
		auto& icon = Icons[i];
		icon = {};
		Slots[i] = CAMPAIGN_NONE;
		if (List) continue;
		char key[32], name[64];
		sprintf_s(key, "Campaign%d", i + 1);
		ini.Get_String(section, key, defaults[i], name, sizeof name);
		if (!*name || !stricmp(name, "no")) continue;
		auto field = [&](const char* suffix, const char* value, AresUI::Name& output) {
			sprintf_s(key, "Campaign%d.%s", i + 1, suffix);
			ini.Get_String(section, key, value, output, sizeof output);
		};
		field("Image", images[i], icon.image);
		field("Palette", palettes[i], icon.palette);
		field("Subline", labels[i], icon.subline);
		field("Tooltip", icon.subline, icon.tooltip);
		if (!*icon.image) continue;
		const auto index = CampaignClass::From_Name(name);
		if (index == CAMPAIGN_NONE || !Campaigns[index]->ScenarioName[0]) continue;
		Slots[i] = index;
		++Count;
	}
	ExtraSlots = Slots[2] != CAMPAIGN_NONE || Slots[3] != CAMPAIGN_NONE;
	TopCount = Count == 4 || (Count == 3 && Slots[2] == CAMPAIGN_NONE) ? 2 : Count ? 1 : 0;
}

int CampaignSelection::Pick(int control) const
{
	const int slot = AresUI::CampaignIcon::Slot(control);
	return slot < 0 || List ? CAMPAIGN_NONE : Slots[slot];
}

bool CampaignSelection::Visible(int index) const
{
	if (index < 0 || index >= Campaigns.Count() || !Campaigns[index]->ScenarioName[0]) return false;
	if (List) return ShowDebug || !Campaigns[index]->DebugOnly;
	for (auto slot : Slots) if (slot == index) return true;
	return false;
}
#endif
// FUNCTION: GAMEMD 0x0046CE10
void __fastcall Read_Battle_INI(CCINIClass & ini)
{
	char name[32];

	int count = ini.Entry_Count("Battles");

	for (int index = 0; index < count; index++) {

		ini.Get_String("Battles", ini.Get_Entry("Battles", index), DAT_00889F64, name, sizeof(name));

		CampaignType ctype = CampaignClass::From_Name(name);
		CampaignClass * campaign;

		if (ctype == CAMPAIGN_NONE) {
			campaign = new CampaignClass(name);
		} else {
			campaign = Campaigns[ctype];
		}

		campaign->Read_INI(ini);
	}
}

// FUNCTION: GAMEMD 0x0046CF80
HRESULT STDMETHODCALLTYPE CampaignClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_CampaignClass;
	return(S_OK);
}

// FUNCTION: GAMEMD 0x0046CFC0
void CampaignClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);

	crc(CDNumber);
	crc(ScenarioName);
	crc(FinalMovie);
}

// FUNCTION: GAMEMD 0x0046D000
HRESULT STDMETHODCALLTYPE CampaignClass::Load(IStream * stream)
{
	HRESULT result = BASECLASS::Load(stream);
	if (SUCCEEDED(result)) {
		new (this) CampaignClass(NoInitClass());

		result = S_OK;
	}
	return(result);
}

// FUNCTION: GAMEMD 0x0046D050
HRESULT STDMETHODCALLTYPE CampaignClass::Save(IStream * stream, BOOL cleardirty)
{
	HRESULT result = BASECLASS::Save(stream, cleardirty);
	if (SUCCEEDED(result)) {
		result = S_OK;
	}
	return(result);
}

// FUNCTION: GAMEMD 0x0046D070
int CampaignClass::Fetch_Object_Size(void) const
{
	return(sizeof(*this));
}

// FUNCTION: GAMEMD 0x0046D080
RTTIType CampaignClass::Fetch_RTTI(void) const
{
	return(RTTI_CAMPAIGN);
}

// SYNTHETIC: GAMEMD 0x0046D090
// ??_GCampaignClass@@UAEPAXI@Z
