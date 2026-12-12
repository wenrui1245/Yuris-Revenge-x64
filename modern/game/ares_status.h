// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

class TechnoClass;
class FootClass;
class WarheadTypeClass;

namespace AresStatus {
void Promotion(TechnoClass &object, bool silent = false);
bool Neutralize(TechnoClass &object, WarheadTypeClass const &effect, TechnoClass *source);
void TeamAction(FootClass *member, int action, int duration);
}
