// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors

static void EffectChecks()
{
    WeaponTypeClass weapon("FXTEST");
    auto &fx = weapon.Effects;
    Check(fx.LaserLegacyBlend == -1 && fx.ProjectileRange == 100000 && !weapon.HasLaserWave() && !fx.HasBoltParticles &&
        fx.Reversed(RTTI_UNIT, true) && !fx.Reversed(RTTI_UNIT, false) && !fx.Reversed(RTTI_INFANTRY, true),
        "stock projectile range, sparks and magnetic wave direction");
    CCINIClass ini;
    ini.Put_String("FXTEST", "Bolt.Color1", "23,45,67");
    ini.Put_String("FXTEST", "Bolt.ParticleSystem", "none");
    ini.Put_String("FXTEST", "Beam.Color", "21,45,65");
    ini.Put_Int("FXTEST", "Beam.Duration", 21);
    ini.Put_String("FXTEST", "Beam.Amplitude", "5.25");
    ini.Put_Int("FXTEST", "LaserThickness", 6);
    ini.Put_String("FXTEST", "Laser.LegacyBlend", "40%");
    ini.Put_String("FXTEST", "ProjectileRange", "2.5");
    ini.Put_String("FXTEST", "IsDetachedRailgun", "yes");
    ini.Put_String("FXTEST", "Wave.IsBigLaser", "yes");
    ini.Put_String("FXTEST", "Wave.ReverseAgainstVehicles", "no");
    ini.Put_String("FXTEST", "Wave.ReverseAgainstAircraft", "yes");
    ini.Put_String("FXTEST", "Wave.Color", "FFh,0,10");
    ini.Put_String("FXTEST", "Wave.Intensity", "0,-256,128");
    fx.Read(ini, "FXTEST");
    Check(fx.BoltColor[0] == 0x172d43 && fx.BoltColor[1] == -1 && fx.HasBoltParticles && !fx.BoltParticles,
        "bolt channels inherit independently and explicit none suppresses sparks");
    const RGBClass owner(1, 2, 3);
    Check(fx.BeamTint(RGBClass(), owner).Get_Red() == 21 && fx.BeamDuration == 21 && fx.BeamAmplitude == 5.25 &&
        fx.LaserThickness == 6 && fx.LaserLegacyBlend == 102 && fx.ProjectileRange == 640 && fx.DetachedRailgun,
        "beam styling, detached trails and fractional projectile range");
    Check(weapon.HasLaserWave() && !fx.Reversed(RTTI_UNIT, true) && fx.Reversed(RTTI_AIRCRAFT, false),
        "explicit wave directions override magnetic defaults");
    auto pixel = fx.Tint(RGBClass(10, 50, 60), 256, owner, 2);
    Check(pixel.Get_Red() == 255 && pixel.Get_Green() == 0 && pixel.Get_Blue() == 100,
        "wave signed intensity combines with hexadecimal color and clamps");
    ini.Put_String("FXTEST", "Laser.LegacyBlend", "0%");
    fx.Read(ini, "FXTEST");
    Check(fx.LaserLegacyBlend == 0, "zero disables additive laser color");
    ini.Put_String("FXTEST", "Laser.LegacyBlend", "101%");
    fx.Read(ini, "FXTEST");
    Check(fx.LaserLegacyBlend == 0, "invalid map blend preserves earlier value");
    fx.HouseBeam = true;
    Check(fx.BeamTint(RGBClass(), owner).Get_Blue() == 3, "house color takes precedence over beam color");
}
