// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

// Apply a single contribution to the engine's per-house coverage counters.
void AresSensorCoverage(Cell center, int radius, HousesType house, bool add, bool disguise = false);
