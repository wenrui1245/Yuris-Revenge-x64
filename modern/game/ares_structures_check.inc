// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors

static void StructureSettingsCheck()
{
    BuildingTypeClass tower("RARESTOWER");
    Check(!tower.CanMassSelect() && tower.ShieldDuration(40) == 40 && tower.RadialIndicatorRadius < 0,
        "structures default to normal selection, protection and automatic radius");
    CCINIClass settings;
    settings.Put_String(tower.Name(), "MassSelectable", "yes");
    settings.Put_String(tower.Name(), "ForceShield.Modifier", "50%");
    settings.Put_String(tower.Name(), "RadialIndicatorRadius", "7");
    settings.Put_String(tower.Name(), "Returnable", "no");
    settings.Put_String(tower.Name(), "Message.Capture", "TXT_CAPTURE");
    settings.Put_String(tower.Name(), "Degrade.Amount", "0");
    settings.Put_String(tower.Name(), "Degrade.Percentage", "25%");
    Check(tower.Read_INI(settings) && tower.CanMassSelect() && tower.ShieldDuration(41) == 20 &&
        tower.RadialIndicatorRadius == 7 && tower.Returnable == 0 && !strcmp(tower.CaptureLabel, "TXT_CAPTURE") &&
        tower.DegradeAmount == 0 && tower.DegradePercentage == .25, "building INI reads overrides including explicit zero");
    CCINIClass overlay;
    overlay.Put_String(tower.Name(), "ForceShield.Modifier", "0");
    Check(tower.Read_INI(overlay) && !tower.ShieldDuration(100) && tower.RadialIndicatorRadius == 7 &&
        tower.CanMassSelect() && !strcmp(tower.CaptureLabel, "TXT_CAPTURE"), "layering retains unrelated settings and disables shield");
}
