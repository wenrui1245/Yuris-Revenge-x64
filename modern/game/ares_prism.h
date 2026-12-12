// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once
#include "ares_factories.h"

class WeaponTypeClass;
class LaserDrawClass;

namespace AresPrism {
enum Mode { Inherit = -1, Disabled, Attack, Forward, Both };
struct Config {
    AresFactories::Mask Targets;
    WeaponTypeClass *Support, *Elite;
    int Roles, Feeds, Size, Length, Delay, Intensity, Damage;
    double Modifier;
    bool HasModifier, CustomTargets, Allies, BreakSupport, Alternate[2];
    Config();
    explicit Config(NoInitClass const &x) : Targets(x) {}
    void Read(CCINIClass const &ini, const char *section, const char *graphic);
    void Detach(AbstractClass const *target);
    HRESULT Load(IStream *stream);
    void CRC(CRCEngine &crc) const;
};

// Intrusive children list. The existing PrismSupportTarget is the parent.
// Only delivered energy is accumulated. Links and timing survive a save mid-charge.
struct Link {
    BuildingClass *Root, *First, *Prev, *Next;
    long long Damage;
    double Modifier;
    unsigned Start, Wait;
    int Depth;
    bool Charging;
};
bool CanAttack(BuildingTypeClass const &type);
bool CanForward(BuildingTypeClass const &type);
void Connect(BuildingClass &sender, BuildingClass &receiver);
void Cancel(BuildingClass &tower);
void Start(BuildingClass &tower);
void Tick(BuildingClass &tower);
void StyleLaser(LaserDrawClass &laser, BuildingClass const &tower, WeaponTypeClass const *weapon);
}
