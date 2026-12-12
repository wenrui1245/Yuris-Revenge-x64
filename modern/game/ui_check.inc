// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors

static void InterfaceChecks()
{
    CCINIClass ini;
    const char* id = "UI_SIDE";
    ini.Put_String(id, "Sidebar.MixFileIndex", "4");
    ini.Put_String(id, "Sidebar.YuriFileNames", "yes");
    ini.Put_String(id, "Sidebar.GDIPositions", "no");
    ini.Put_String(id, "ToolTipColor", "191,239,255");
    ini.Put_String(id, "MessageTextColor", "DarkBlue");
    ini.Put_String(id, "LoadingTheme", "NUMLOAD");
    ini.Put_String(id, "CampaignScore.Transition", "anim.shp");
    ini.Put_String(id, "MultiplayerScore.Bars", "bar~~.pcx");
    ini.Put_String(id, "GraphicalText.Palette", "text.pal");
    SideClass side(id);
    side.Read_Defaults(ini);
    const int index = Sides.Count() - 1;
    const auto& ui = AresUI::ForSide(index);
    Check(&ui == &side.UI && ui.mix == 4 && AresUI::Style(index) == 2 && AresUI::Yuri(index),
        "custom sidebar files and layout resolve by selected side");
    Check(ui.hasColor && ui.red == 191 && ui.green == 239 && ui.blue == 255 &&
        !strcmp(ui.message, "DarkBlue"), "side message and tooltip colors are independent");
    Check(!strcmp(ui.loading, "NUMLOAD") && !strcmp(ui.transition, "anim.shp") &&
        !strcmp(ui.bannerPal, "text.pal"), "loading, result banner and score assets");
    AresUI::Name bar{};
    Check(ui.Bar(0, bar) && !strcmp(bar, "bar01.pcx") && ui.Bar(9, bar) && !strcmp(bar, "bar10.pcx") &&
        !ui.Bar(-1, bar) && !ui.Bar(10, bar), "multiplayer bars use bounded one-based substitution");
    CCINIClass overlay;
    overlay.Put_String(id, "Sidebar.MixFileIndex", "-2");
    overlay.Put_String(id, "Sidebar.YuriFileNames", "no");
    overlay.Put_String(id, "ToolTipColor", "1,2");
    overlay.Put_String(id, "MultiplayerScore.Bars", "fixed%s.pcx");
    side.Read_Defaults(overlay);
    Check(ui.mix == 4 && !AresUI::Yuri(index) && ui.red == 191 && !strcmp(ui.loading, "NUMLOAD") &&
        ui.Bar(2, bar) && !strcmp(bar, "fixed%s.pcx"), "UI overlays preserve absent and invalid fields");
    Check(!AresUI::ForSide(-1).mix && !AresUI::ForCountry(HouseTypes.Count()).title[0],
        "invalid country and side use empty overrides");
    ini.Put_String(id, "File.LoadScreen", "custom.shp");
    ini.Put_String(id, "File.LoadScreenPAL", "custom.pal");
    ini.Put_String(id, "LoadScreenText.SpecialName", "Name:Special");
    ini.Put_String(id, "File.ObserverFlagAltPalette", "yes");
    AresUI::Country country{};
    country.Read(ini, id);
    Check(!strcmp(country.screen, "custom.shp") && !strcmp(country.palette, "custom.pal") &&
        !strcmp(country.special, "Name:Special") && country.altFlag, "country loading and observer assets");
    ini.Put_String(id, "CameoPalette", "unit.pal");
    ini.Put_String(id, "CameoPCX", "unit.pcx");
    ini.Put_String(id, "AltCameoPCX", "vet.pcx");
    ini.Put_String(id, "SidebarPalette", "special.pal");
    ini.Put_String(id, "SidebarPCX", "special.pcx");
    AresUI::Cameo unit{}, special{};
    unit.Read(ini, id, false);
    special.Read(ini, id, true);
    Check(!strcmp(unit.palette, "unit.pal") && !strcmp(unit.pcx, "unit.pcx") && !strcmp(unit.veteran, "vet.pcx")
        && !strcmp(special.palette, "special.pal") && !strcmp(special.pcx, "special.pcx") && !special.veteran[0],
        "techno and special cameos use separate INI namespaces");
    Check(!AresUI::Shape("bad.pal") && !AresUI::Asset("bad.shp", nullptr, true) &&
        !AresUI::Picture("") && !AresUI::Palette("", nullptr), "invalid asset types never reach the renderer");
    auto* stock = AresUI::Banner();
    std::snprintf(side.UI.banner, sizeof side.UI.banner, "yr-ui-%lu.shp", GetCurrentProcessId());
    HANDLE out = CreateFileA(side.UI.banner, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    Check(out != INVALID_HANDLE_VALUE, "create isolated side banner fixture");
    if (out != INVALID_HANDLE_VALUE) {
        unsigned char data[sizeof(SHPStruct) + 4 * sizeof(SHPFrame) + 1]{};
        data[2] = data[4] = 1;
        data[6] = 4;
        SHPFrame last{};
        last.Width = last.Height = 1;
        last.Offset = int(sizeof(data) - 1);
        memcpy(data + sizeof(SHPStruct) + 3 * sizeof(SHPFrame), &last, sizeof last);
        data[last.Offset] = 42;
        DWORD written = 0;
        Check(WriteFile(out, data, sizeof data, &written, nullptr) && written == sizeof data, "write side banner");
        CloseHandle(out);
        AresUI::PrepareSide(index);
        auto* image = AresUI::Banner();
        Check(image && image != stock && image->Get_Count() == 4 &&
            image->GetPixels(3) && *image->GetPixels(3) == 42, "side banner loads after selecting faction");
        AresUI::PrepareSide(-1);
        Check(DeleteFileA(side.UI.banner) && AresUI::Banner() == stock,
            "switching factions releases the override and restores stock banner");
    }
    // An odd-width observer image has a padding byte at the end of each row.
    char filename[72];
    std::snprintf(filename, sizeof filename, "yr-ui-%lu.PCX", GetCurrentProcessId());
    auto write = [&](unsigned char run) {
        unsigned char data[128 + 4 + 769]{};
        data[0] = 10; data[1] = 5; data[2] = 1; data[3] = 8;
        data[10] = 1; data[65] = 1; data[66] = 2;
        data[128] = run; data[129] = 1; data[130] = 0; data[131] = 0;
        data[132] = 12; data[136] = data[137] = data[138] = 255;
        HANDLE out = CreateFileA(filename, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (out == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        bool ok = WriteFile(out, data, sizeof data, &written, nullptr) && written == sizeof data;
        CloseHandle(out);
        return ok;
    };
    const bool created = write(0xc2);
    auto image = created ? AresUI::Picture(filename) : nullptr;
    Check(image && image->Get_Width() == 1 && image->Get_Height() == 2 &&
        image->Get_Pixel(Point2D(0, 0)) == DSurface::Build_Hicolor_Pixel(255, 255, 255) &&
        image->Get_Pixel(Point2D(0, 1)) == 0, "indexed UI PCX respects scanline padding");
    Check(created && DeleteFileA(filename) && image && AresUI::Picture(filename) == image,
        "cached PCX survives source closure");
    AresUI::ResetAssets();
    const bool corrupt = write(0xc3);
    const bool rejected = corrupt && !AresUI::Picture(filename);
    Check(corrupt && DeleteFileA(filename) && rejected,
        "invalid scanline run rejected after theater reset");
    AresUI::ResetAssets();
}
