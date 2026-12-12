// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors

static void PayloadChecks(RulesClass &)
{
    // No locomotor COM registration is needed to exercise the real cargo and occupant lists.
    struct Passenger final : InfantryClass {
        Passenger(InfantryTypeClass *type, HouseClass *owner) : InfantryClass(nullptr, nullptr)
        {
            Class = type;
            House = owner;
        }
        ~Passenger() override { Class = nullptr; House = nullptr; }
        bool Limbo() override { IsInLimbo = true; return true; }
    };
    struct Troop final : InfantryTypeClass {
        using InfantryTypeClass::InfantryTypeClass;
        ObjectClass *Create_One_Of(HouseClass *owner) const override
        {
            return new Passenger(const_cast<Troop *>(this), owner);
        }
    };
    HouseTypeClass country("PLCOUNTRY");
    HouseClass owner(&country);
    Troop a("PLFIRST"), b("PLSECOND");
    VehicleOrder carrier("PLCAR"), nested("PLNEST");
    AircraftOrder plane("PLANE2");
    BuildingTypeClass fort("PLFORT"), reactor("PLABS");
    CCINIClass ini;
    ini.Put_String(carrier.Name(), "InitialPayload.Types", "PLNEST,PLFIRST,PLBAD,PLSECOND,PLFIRST");
    ini.Put_String(carrier.Name(), "InitialPayload.Nums", "1,1,0,2");
    ini.Put_String(nested.Name(), "InitialPayload.Types", "PLCAR");
    ini.Put_String(plane.Name(), "InitialPayload.Types", "PLFIRST,PLFIRST,PLSECOND");
    ini.Put_String(fort.Name(), "InitialPayload.Types", "PLCAR,PLSECOND,PLFIRST");
    ini.Put_String(reactor.Name(), "InitialPayload.Types", "PLFIRST");
    ini.Put_String(a.Name(), "InitialPayload.Types", "PLSECOND");
    ini.Put_Int(carrier.Name(), "Passengers", 4);
    auto &list = carrier.InitialPayload;
    nested.InitialPayload.Read(ini, nested);
    a.InitialPayload.Read(ini, a);
    Check(carrier.TechnoTypeClass::Read_INI(ini) && list.Types.Count() == 5 &&
        list.Types[0] == &nested && list.Types[2] == nullptr && list.Counts.Count() == 4 &&
        !a.InitialPayload.Types.Count(), "initial payload preserves count slots and disallows infantry carriers");
    auto empty = [](TechnoClass &host) {
        while (auto *p = host.Cargo.Detach_Object()) delete p;
    };
    Product unit(carrier, owner, RTTI_UNIT);
    list.Apply(unit);
    auto *first = unit.Cargo.Detach_Object();
    auto *second = unit.Cargo.Detach_Object();
    auto *third = unit.Cargo.Detach_Object();
    auto *fourth = unit.Cargo.Detach_Object();
    Check(first && second && third && fourth && first->TClass == &a && second->TClass == &b &&
        third->TClass == &b && fourth->TClass == &a && first->Transporter == &unit && first->House == &owner &&
        first->IsInLimbo, "payload uses the last count, skips nested types and caps the native LIFO chain");
    delete first;
    delete second;
    delete third;
    delete fourth;
    list.Apply(unit);
    Check(unit.InitialPayloadApplied && !unit.Cargo.How_Many(), "a second unlimbo after unloading cannot refill cargo");
    empty(unit);

    plane.MaxPassengers = 2;
    plane.InitialPayload.Read(ini, plane);
    Product transport(plane, owner, RTTI_AIRCRAFT);
    transport.Cargo.Attach(b.Create_One_Of(&owner)->As_InfantryClass());
    plane.InitialPayload.Apply(transport);
    Check(transport.Cargo.How_Many() == 2 && transport.Cargo.Attached_Object()->TClass == &a,
        "aircraft payload defaults to one and respects an existing passenger");
    empty(transport);

    fort.CanBeOccupied = true;
    fort.MaxNumberOccupants = 1;
    fort.InitialPayload.Read(ini, fort);
    BuildingClass bunker(&fort, &owner);
    fort.InitialPayload.Apply(bunker);
    Check(bunker.Occupants.Count() == 1 && bunker.Occupants[0]->Class == &b &&
        !bunker.Cargo.How_Many(), "initial garrisons use occupant capacity and reject vehicles");
    while (bunker.Occupants.Count()) {
        auto *inf = bunker.Occupants[0];
        bunker.Occupants.Delete(inf);
        delete inf;
    }

    reactor.InfantryAbsorb = true;
    reactor.MaxPassengers = 1;
    reactor.ExtraPower = 10;
    reactor.InitialPayload.Read(ini, reactor);
    BuildingClass plant(&reactor, &owner);
    owner.RecalcPower = false;
    reactor.InitialPayload.Apply(plant);
    Check(plant.Cargo.How_Many() == 1 && plant.Cargo.Attached_Object()->Absorbed && owner.RecalcPower,
        "absorbers use cargo, set absorption and request a power update");
    empty(plant);

    CCINIClass layer;
    layer.Put_String(carrier.Name(), "InitialPayload.Nums", "0,2");
    list.Read(layer, carrier);
    Check(list.Types.Count() == 5 && list.Counts.Count() == 2 && list.Counts[1] == 2,
        "a map can override only the initial counts");
    IStream *stream = nullptr;
    LARGE_INTEGER zero{};
    AresPayload::Manifest restored;
    bool loaded = SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) && SUCCEEDED(list.Save(stream)) &&
        SUCCEEDED(stream->Seek(zero, STREAM_SEEK_SET, nullptr)) && SUCCEEDED(restored.Load(stream));
    if (loaded) {
        TechnoTypeClass *types[] = {&a, &b, &nested};
        for (auto *type : types)
            loaded = loaded && SUCCEEDED(Swizzler.Here_I_Am(reinterpret_cast<SwizzleID>(type), type));
        loaded = loaded && SUCCEEDED(Swizzler.Reset());
    }
    if (stream) stream->Release();
    Swizzler.Discard();
    Check(loaded && restored.Types.Count() == 5 && restored.Types[1] == &a && restored.Types[2] == nullptr &&
        restored.Types[3] == &b && restored.Counts.Count() == 2, "payload round trip restores references and short counts");
    list.Detach(&a);
    Check(list.Types.Count() == 5 && !list.Types[1] && !list.Types[4] && list.Types[3] == &b,
        "removed payload types leave stable count positions");
}
