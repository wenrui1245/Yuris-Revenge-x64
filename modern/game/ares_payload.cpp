// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "always.h"
#include "geometry.h"
#include "ares_payload.h"
#include "ares_drop.h"
#include "building.h"
#include "builtype.h"
#include "ccini.h"
#include "house.h"
#include "infantry.h"
#include "swizzle.h"

namespace AresPayload {
void Manifest::Read(CCINIClass const &ini, TechnoTypeClass const &type)
{
    if (type.Fetch_RTTI() == RTTI_INFANTRYTYPE) return;
    if (ini.Is_Present(type.Name(), "InitialPayload.Types")) {
        AresDrop::ReadUnits(ini, type.Name(), "InitialPayload.Types", Types);
        if (Types.Count() == 1 && !Types[0]) Types.Clear();
    }
    if (ini.Is_Present(type.Name(), "InitialPayload.Nums"))
        Counts = ini.Get_IntList(type.Name(), "InitialPayload.Nums", TypeList<int>());
}

void Manifest::Detach(AbstractClass const *target)
{
    if (!Types.Count() || (target->Fetch_RTTI() != RTTI_INFANTRYTYPE && target->Fetch_RTTI() != RTTI_UNITTYPE)) return;
    for (int i = 0; i < Types.Count(); ++i) if (Types[i] == target) Types[i] = nullptr;
}

void Manifest::Apply(TechnoClass &host) const
{
    if (host.InitialPayloadApplied || !Types.Count() || !host.House) return;
    host.InitialPayloadApplied = true;
    const auto kind = host.Fetch_RTTI();
    if (kind != RTTI_BUILDING && kind != RTTI_UNIT && kind != RTTI_AIRCRAFT) return;
    auto *building = kind == RTTI_BUILDING ? static_cast<BuildingClass *>(&host) : nullptr;
    const bool garrison = building && building->Class->CanBeOccupied;
    if (building && !garrison && !building->Class->InfantryAbsorb) return;
    const auto *carrier = host.Techno_Type_Class();
    const int capacity = garrison ? building->Class->MaxNumberOccupants : carrier->MaxPassengers;
    const int used = garrison ? building->Occupants.Count() : host.Cargo.How_Many();
    if (capacity <= used) return;

    // InitialPayload counts objects. Manual boarding performs the separate size checks.
    int room = capacity - used;
    FootClass *head = nullptr, *first = nullptr;
    for (int i = 0; i < Types.Count() && room; ++i) {
        auto *type = Types[i];
        if (!type || type->InitialPayload.Types.Count()) continue;
        if (type->Fetch_RTTI() != RTTI_INFANTRYTYPE && (building || type->Fetch_RTTI() != RTTI_UNITTYPE)) continue;
        const int n = Counts.Count() ? Counts[i < Counts.Count() ? i : Counts.Count() - 1] : 1;
        for (int left = n; left > 0 && room; --left) {
            auto *passenger = static_cast<FootClass *>(type->Create_One_Of(host.House));
            if (!passenger) break;
            passenger->Limbo();
            if (garrison) {
                if (!building->Occupants.Add(static_cast<InfantryClass *>(passenger))) {
                    delete passenger;
                    return;
                }
            } else {
                if (building) {
                    passenger->Absorbed = true;
                    if (passenger->CountedAsOwnedSpecial) {
                        --host.House->CurInfantry;
                        passenger->CountedAsOwnedSpecial = false;
                    }
                } else {
                    if (carrier->OpenTopped) host.EnteredOpenTopped(passenger);
                    passenger->Transporter = &host;
                }
                if (!first) first = passenger;
                passenger->Next = head;
                head = passenger;
            }
            --room;
        }
    }
    // One attach preserves the stock LIFO order without recounting the cargo for every entry.
    if (!head) return;
    host.Cargo.Attach(head);
    if (building) {
        if (building->Class->ExtraPower > 0) host.House->RecalcPower = true;
    } else if (carrier->Gunner && !used) {
        static_cast<FootClass &>(host).ReceiveGunner(first);
    }
}

void Manifest::CRC(CRCEngine &crc) const
{
    crc(Types.Count());
    for (int i = 0; i < Types.Count(); ++i) {
        crc(Types[i] ? int(Types[i]->Fetch_RTTI()) : -1);
        crc(Types[i] ? Types[i]->Fetch_Heap_ID() : -1);
    }
    crc(Counts.Count());
    for (int i = 0; i < Counts.Count(); ++i) crc(Counts[i]);
}

HRESULT Manifest::Load(IStream *stream)
{
    auto hr = Types.Load(stream);
    if (FAILED(hr) || FAILED(hr = Counts.Load(stream))) return hr;
    for (int i = 0; i < Types.Count(); ++i) Swizzle_Pointer(&Types[i]);
    return S_OK;
}

HRESULT Manifest::Save(IStream *stream) const
{
    auto hr = Types.Save(stream);
    return FAILED(hr) ? hr : Counts.Save(stream);
}
}
