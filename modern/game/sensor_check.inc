// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors

static void SensorChecks()
{
    BuildingTypeClass tower("ARRTEST");
    CCINIClass ini;
    Check(tower.SensorWarn, "sensor alerts default to enabled");
    ini.Put_Int(tower.Name(), "SensorsSight", 2);
    ini.Put_String(tower.Name(), "SensorArray.Warn", "no");
    Check(tower.TechnoTypeClass::Read_INI(ini) && tower.SensorsSight == 2 && !tower.SensorWarn,
        "sensor radius and alert suppression are independent type properties");

    const auto house = static_cast<HousesType>(1);
    const int size = Map.Array.Length();
    const int needed = MAP_CELL_W + 4;
    if (size < needed) Map.Array.Resize(needed);
    for (int i = size; i < needed; ++i) Map.Array[i] = nullptr;
    CellClass samples[4];
    CellClass *saved[4];
    for (int x = 0; x < 4; ++x) {
        saved[x] = Map.Array[x];
        samples[x].CellID = Cell(x, 0);
        Map.Array[x] = &samples[x];
    }
    Cell center(1, 0);
    AresSensorCoverage(center, 2, house, true);
    AresSensorCoverage(center, 2, house, true);
    AresSensorCoverage(center, 1, house, true, true);
    Check(samples[0].Is_Sensed(house) && samples[2].Is_Sensed(house) && !samples[3].Is_Sensed(house)
        && samples[1].Is_Disguise_Sensed(house) && !samples[0].Is_Disguise_Sensed(house),
        "sensor coverage clips at the map edge and keeps disguise coverage separate");
    AresSensorCoverage(center, 2, house, false);
    Check(samples[1].Is_Sensed(house), "overlap survives removal of the first detector");
    AresSensorCoverage(center, 2, house, false);
    AresSensorCoverage(center, 2, house, false);
    Check(!samples[1].Is_Sensed(house) && samples[1].Is_Disguise_Sensed(house),
        "removing sensors does not wrap counters or clear disguise detectors");
    AresSensorCoverage(center, 1, house, false, true);
    Check(!samples[1].Is_Disguise_Sensed(house), "disguise detector deactivation");
    HouseTypeClass side("ARRCOUNTRY");
    HouseClass owner(&side);
    tower.IsSensorArray = true;
    tower.CloakRadiusInCells = 9;
    BuildingClass detector(&tower, &owner);
    detector.IsInLimbo = false;
    detector.IsOn = true;
    detector.Strength = 100;
    detector.IsPoweredOn = false;
    detector.SensorArrayActivate(center);
    Check(!detector.SensorActive && detector.GetRadialIndicatorRange() == 2,
        "offline sensors remain inactive and use SensorsSight for the radial indicator");
    detector.IsPoweredOn = true;
    detector.SensorArrayActivate(center);
    detector.SensorArrayActivate(center);
    Check(detector.SensorActive && samples[1].Is_Sensed(owner.HeapID), "online building registers its owner's sensor coverage");
    detector.SensorArrayDeactivate(center);
    Check(!samples[1].Is_Sensed(owner.HeapID), "repeated activation only adds one contribution");
    detector.IsInLimbo = true;
    for (int x = 0; x < 4; ++x) Map.Array[x] = saved[x];
    if (size < needed) Map.Array.Resize(size);
}
