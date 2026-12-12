// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "game/ares_flight.h"
#include "isotype.h"
#include <string>
#include "ares_screenshot_check.inc"

static void ResourceBankChecks()
{
    CCINIClass terrain;
    Check(int(IsometricTileTypeClass::Median_Set(terrain)) == 71,
        "missing terrain Medians uses set 71 before tile ID resolution");
    terrain.Put_Int("General", "Medians", 13);
    Check(int(IsometricTileTypeClass::Median_Set(terrain)) == 13, "explicit terrain set wins");

    // All fixture files are CREATE_NEW, and only those actually created are removed.
    char prefix[64];
    std::snprintf(prefix, sizeof(prefix), "yr-bank-%lu-", GetCurrentProcessId());
    std::vector<std::string> files;
    auto write = [&](const char *suffix, const void *data, DWORD length) {
        const auto path = std::string(prefix) + suffix;
        auto file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        files.push_back(path);
        DWORD written = 0;
        bool ok = WriteFile(file, data, length, &written, nullptr) && written == length;
        CloseHandle(file);
        return ok;
    };
    struct Table {
        unsigned magic, version;
        int count;
        AudioIDXEntry entries[2];
    };
    Table base{0, 2, 2, {{"Voice", 1, 2, 22050, 4, 0}, {"old", 0, 1, 8000, 0, 0}}};
    Table patch{0, 1, 1, {{"new", 0, 1, 16000, 0, 0}}};
    Table later{0, 2, 2, {{"VOICE", 2, 2, 11025, 0, 0}, {"old", 999, 8, 44100, 1, 0}}};
    const bool created = write(".idx", &base, sizeof(base)) && write(".bag", "abc", 3) &&
        write("01.idx", &patch, 44) && write("01.bag", "d", 1) &&
        write("98.idx", &base, 12) && write("98.bag", "e", 1) &&
        write("99.idx", &later, sizeof(later)) && write("99.bag", "xxfg", 4);
    Check(created, "write isolated audio packs with sparse patch numbers");
    if (created) {
        auto *bank = AudioIDXData::Create(prefix, nullptr);
        Check(bank && bank->SampleCount == 3, "merged index skips truncated tables and coalesces case variants");
        if (bank) {
            auto sample = [&](const char *name, const char *payload, int length, int rate) {
                const int id = bank->FindSampleIndex(name);
                char bytes[8]{};
                AudioFormat format{};
                return id >= 0 && bank->OpenSample(id) && bank->GetSampleInformation(id, &format) &&
                    format.Rate == rate && bank->ReadSample(bytes, 8) == length &&
                    !memcmp(bytes, payload, length) && !bank->ReadSample(bytes, 1);
            };
            Check(sample("voice", "fg", 2, 11025) && sample("old", "a", 1, 8000) &&
                sample("NEW", "d", 1, 16000) && sample("Voice", "fg", 2, 11025),
                "later packs override payload and format while invalid offsets preserve the original");
            bank->Destroy();
        }
    }
    for (const auto &file : files) Check(DeleteFileA(file.c_str()), "all audio bank handles close after destruction");
}

static void FlightChecks(RulesClass &rules)
{
    ResourceBankChecks();
    ScreenshotChecks();
    WeaponTypeClass weapon("FLTWP"), replacement("FLTNEW");
    WarheadTypeClass wh("FLTWH");
    AnimTypeClass trail("FLTTRAIL");
    AircraftTypeClass missile("FLTMIS");
    BulletTypeClass round("FLTPROJ");
    Check(round.Scatter_Min(255) == 127 && round.Scatter_Max(255) == 255 &&
        !round.Splits && !round.Around_Target() && round.RetargetSelf && round.AirburstSpread == 1.5,
        "ordinary projectiles retain half scatter and 3x3 airburst defaults");
    round.FlakScatter = true;
    Check(round.Scatter_Min(255) == 0, "visible flak has a zero lower bound");
    round.IsInvisible = true;
    Check(round.Scatter_Min(255) == 127, "invisible flak uses half scatter");
    CCINIClass ini;
    const char *id = round.Name();
    ini.Put_String(id, "Splits", "yes");
    ini.Put_String(id, "RetargetSelf", "no");
    ini.Put_String(id, "RetargetAccuracy", "75%");
    ini.Put_String(id, "BallisticScatter.Min", "0.25");
    ini.Put_String(id, "BallisticScatter.Max", "1.5");
    ini.Put_String(id, "AirburstWeapon", weapon.Name());
    Check(round.Read_INI(ini) && round.Splits && round.Around_Target() && !round.RetargetSelf &&
        round.RetargetAccuracy == 0.75 && round.Scatter_Min(255) == 64 && round.Scatter_Max(255) == 384 &&
        round.AirburstWeapon == &weapon, "split settings inherit the target and convert scatter cells to leptons");
    CCINIClass layer;
    layer.Put_String(id, "AroundTarget", "no");
    Check(round.Read_INI(layer) && !round.Around_Target() && round.Splits,
        "explicit split origin overrides the inherited target");
    int count = 0;
    AresFlight::AirburstCells(Cell(8, 8), 1.5, [&](Cell) { ++count; });
    Check(count == 9, "airburst covers the nine default cells");
    count = 0;
    AresFlight::AirburstCells(Cell(0, 0), 2, [&](Cell) { ++count; });
    Check(count == 6, "airburst clips the circle at array edges");
    AresFlight::Candidates targets;
    targets.Add(&round);
    targets.Add(&weapon);
    Check(targets.Take(2) == nullptr && targets.Take(0) == &round &&
        targets.Take(0) == &weapon && targets.Count() == 0, "each alternate target is consumed once");

    id = missile.Name();
    ini.Put_String(id, "Missile.Custom", "yes");
    ini.Put_Int(id, "Missile.PauseFrames", 3);
    ini.Put_Int(id, "Missile.TiltFrames", 5);
    ini.Put_String(id, "Missile.PitchFinal", "0.75");
    ini.Put_Int(id, "Missile.EliteDamage", 42);
    ini.Put_String(id, "Missile.EliteWarhead", wh.Name());
    ini.Put_String(id, "Missile.Weapon", weapon.Name());
    ini.Put_String(id, "Missile.TakeOffAnim", "<none>");
    ini.Put_String(id, "Missile.TrailerAnim", trail.Name());
    ini.Put_Int(id, "Missile.TrailerSeparation", 8);
    Check(missile.Crashable && missile.CrashSpin && missile.SmokeChanceRed == 10 &&
        missile.SmokeChanceDead == 80 && missile.CarryallSizeLimit == -1,
        "aircraft crash, smoke and lift defaults");
    ini.Put_String(id, "CrashSpin", "no");
    ini.Put_String(id, "Smoke.Anim", trail.Name());
    ini.Put_Int(id, "Smoke.ChanceDead", 45);
    ini.Put_Int(id, "Smoke.ChanceRed", 0);
    ini.Put_Int(id, "Carryall.SizeLimit", 3);
    missile.Read_Aircraft_Effects(ini);
    missile.Read_Aircraft_Effects(layer);
    Check(!missile.CrashSpin && missile.SmokeChanceDead == 45 && missile.SmokeChanceRed == 0 &&
        missile.SmokeAnim == &trail && missile.CarryallSizeLimit == 3,
        "smoke and carryall overrides persist through an unrelated layer");

    UnitTypeClass cargo("FLTCARGO");
    cargo.Size = 3.5;
    cargo.Organic = cargo.NonVehicle = false;
    Check(cargo.Can_Be_Lifted(-1, false) && !cargo.Can_Be_Lifted(missile.CarryallSizeLimit, false),
        "carryalls compare fractional size without truncation");
    cargo.Organic = true;
    Check(!cargo.Can_Be_Lifted(-1, false), "organic cargo is rejected by default");
    layer.Put_String(cargo.Name(), "Carryall.Allowed", "yes");
    Check(cargo.Read_INI(layer) && cargo.Can_Be_Lifted(-1, false) && !cargo.Can_Be_Lifted(-1, true),
        "forced lift permission cannot override an active parasite");

    auto &flight = missile.Flight;
    Check(flight.Fall_Speed(-1, true, -3) == -2 && flight.Fall_Speed(-3, true, -3) == -3 &&
        flight.Fall_Speed(-4, false, -5) == -5, "unset fall maxima use current rules");
    ini.Put_Int(id, "FallRate.Parachute", 2);
    ini.Put_Int(id, "FallRate.NoParachute", 5);
    ini.Put_Int(id, "FallRate.ParachuteMax", -7);
    ini.Put_Int(id, "FallRate.NoParachuteMax", -24);
    ini.Put_String(id, "DigIn", trail.Name());
    ini.Put_String(id, "DigOut", "<none>");
    ini.Put_String(id, "VoiceAirstrikeAbort", "<none>");
    flight.Read(ini, id);
    Check(flight.Fall_Speed(-6, true, -3) == -7 && flight.Fall_Speed(-10, false, -50) == -15 &&
        flight.Fall_Speed(-21, false, -50) == -24 && flight.DigIn == &trail &&
        flight.HasDigOut && !flight.DigOut, "fall profiles and dig directions are independent");
    flight.AttackVoice = 6;
    Check(cargo.Flight.Voice(false, flight.Voice(false, 2)) == 6 && flight.Voice(true, 3) == -1,
        "airstrike voices use the aircraft before the global default and accept silence");
    cargo.Flight.AttackVoice = 8;
    Check(cargo.Flight.Voice(false, flight.Voice(false, 2)) == 8,
        "a designator voice has priority over the airstrike aircraft");
    Check(missile.Rocket_Data() == &missile.Missile && missile.Missile.Type == &missile &&
        missile.Missile.PitchFinal == 0.75 && missile.Missile.PauseFrames + missile.Missile.TiltFrames == 8 &&
        missile.Missile_Weapon(false) == &weapon && !missile.Missile_Weapon(true) &&
        missile.Missile.EliteDamage == 42 && missile.MissileEliteWarhead == &wh &&
        !missile.MissileTakeOffAnim && missile.MissileTrailerAnim == &trail && missile.MissileTrailerSeparation == 8,
        "custom rockets retain animation overrides and do not inherit the rookie weapon at elite");

    IStream *stream = nullptr;
    bool ok = SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) &&
        SUCCEEDED(missile.Save(stream, FALSE)) && SUCCEEDED(round.Save(stream, FALSE));
    missile.CustomMissile = false;
    missile.MissileWeapon = nullptr;
    round.Splits = false;
    ok = ok && SUCCEEDED(stream->Seek({}, STREAM_SEEK_SET, nullptr)) && SUCCEEDED(missile.Load(stream)) &&
        SUCCEEDED(round.Load(stream)) &&
        SUCCEEDED(Swizzler.Here_I_Am(reinterpret_cast<SwizzleID>(&weapon), &replacement)) &&
        SUCCEEDED(Swizzler.Here_I_Am(reinterpret_cast<SwizzleID>(&wh), &wh)) &&
        SUCCEEDED(Swizzler.Here_I_Am(reinterpret_cast<SwizzleID>(&trail), &trail)) &&
        SUCCEEDED(Swizzler.Reset());
    if (stream) stream->Release();
    Swizzler.Discard();
    Check(ok && round.Splits && round.AirburstWeapon == &replacement && !round.Around_Target() &&
        missile.Missile_Weapon(false) == &replacement && missile.Missile.Type == &missile &&
        missile.MissileEliteWarhead == &wh && missile.MissileTrailerAnim == &trail &&
        missile.SmokeAnim == &trail && missile.Flight.DigIn == &trail && missile.Flight.FreeMax == -24,
        "projectile and missile save restores scalar state and relocated references");
    missile.Detach(&replacement, false);
    Check(missile.MissileWeapon == &replacement, "temporary detach retains the payload");
    missile.Detach(&trail);
    Check(!missile.SmokeAnim && !missile.Flight.DigIn && !missile.MissileTrailerAnim,
        "animation removal invalidates smoke, tunnel and missile references");
    missile.Detach(&replacement);
    round.Detach(&replacement);
    Check(!missile.MissileWeapon && !round.AirburstWeapon, "permanent detach clears payload references");
}
