// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "always.h"
#include "geometry.h"
#include "airctype.h"
#include "builtype.h"
#include "ccini.h"
#include "factory.h"
#include "house.h"
#include "houstype.h"
#include "infatype.h"
#include "rules.h"
#include "_rules.h"
#include "scenario.h"
#include "session.h"
#include "unittype.h"
#include <cstdio>
#include <climits>

namespace {
int failures = 0;
void Check(bool result, const char* name)
{
    std::printf("%s %s\n", result ? "PASS" : "FAIL", name);
    failures += !result;
}

class Product final : public TechnoClass {
public:
    Product(TechnoTypeClass const& type, HouseClass& owner, RTTIType kind)
        : TechnoClass(&owner), type_(&type), kind_(kind)
    {
        owner.Tracking_Add(this);
    }
    ~Product() override { if (CountedAsOwned && House) House->Tracking_Remove(this); }
    HRESULT STDMETHODCALLTYPE GetClassID(CLSID*) override { return E_NOTIMPL; }
    RTTIType Fetch_RTTI() const override { return kind_; }
    int Fetch_Object_Size() const override { return sizeof(*this); }
    ObjectTypeClass const* Class_Of() const override { return type_; }
    void Death_Announcement(TechnoClass const*) const override {}
    bool ForceCreate(Coord&, unsigned) override { return false; }
private:
    TechnoTypeClass const* type_;
    RTTIType kind_;
};

template<class Base, RTTIType Kind> class Order final : public Base {
public:
    explicit Order(const char* name) : Base(name) { this->Cost = 100; }
    ObjectClass* Create_One_Of(HouseClass* owner) const override { return new Product(*this, *owner, Kind); }
};
using VehicleOrder = Order<UnitTypeClass, RTTI_UNIT>;
using InfantryOrder = Order<InfantryTypeClass, RTTI_INFANTRY>;
using AircraftOrder = Order<AircraftTypeClass, RTTI_AIRCRAFT>;

class Queue {
public:
    Queue(HouseClass& owner, TechnoTypeClass const& type) : owner_(owner), type_(type)
    {
        owner_.Set_Factory(&factory, type_.Fetch_RTTI(), type_.Naval, 0);
        Check(factory.Set(type_, owner_, false), "create current production object");
    }
    ~Queue()
    {
        factory.Abandon();
        owner_.Set_Factory(nullptr, type_.Fetch_RTTI(), type_.Naval, 0);
    }
    bool Add(TechnoTypeClass const& type) { return factory.Set(type, owner_, false); }
    FactoryClass factory;
private:
    HouseClass& owner_;
    TechnoTypeClass const& type_;
};

void PositiveLimit(HouseClass& owner, TechnoTypeClass& type, const char* name)
{
    std::printf("CASE %s\n", name);
    type.BuildLimit = 3;
    Queue queue(owner, type);
    Check(queue.Add(type), "positive limit accepts the second order");
    Check(queue.Add(type), "positive limit accepts the last permitted order");
    Check(!queue.Add(type) && queue.factory.Total(&type) == 3,
        "positive limit rejects the first excess order");
    Check(queue.factory.Remove_From_Queue(&type) && !owner.FUN_0050B370(&type),
        "cancelling a waiting order restores exactly one slot");
    Check(queue.Add(type) && !queue.Add(type), "refill the cancelled slot without exceeding the limit");
}

void NegativeLimit(HouseClass& owner, TechnoTypeClass& type)
{
    type.BuildLimit = -3;
    Queue queue(owner, type);
    Check(queue.Add(type) && queue.Add(type), "negative lifetime limit accepts three pending orders");
    Check(!queue.Add(type) && queue.factory.Total(&type) == 3,
        "negative lifetime limit still counts the current object in the queue");
}

void UncountedObject(HouseClass& owner, VehicleOrder& type)
{
    type.BuildLimit = 2;
    Queue queue(owner, type);
    Check(queue.Add(type) && !queue.Add(type) && queue.factory.Total(&type) == 2,
        "objects absent from ownership counters remain counted by the queue");
}
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    RulesClass rules;
    Rule = &rules;
    rules.MaximumQueuedObjects = 20;
    ScenarioClass scenario;
    Scen = &scenario;
    HouseTypeClass country("LIMITCOUNTRY");
    VehicleOrder vehicle("LIMITVEH"), ship("LIMITSHIP"), other("LIMITOTHER");
    InfantryOrder infantry("LIMITINF");
    AircraftOrder plane("LIMITPLANE"), padPlane("LIMITPAD"), otherPad("LIMITPAD2");
    HouseClass owner(&country);
    owner.Credits = 10000;
    Session.Type = GAME_NORMAL;
    CCINIClass defaults;
    defaults.Put_String(vehicle.Name(), "Name", "Production limit fixture");
    Check(vehicle.TechnoTypeClass::Read_INI(defaults) && vehicle.BuildLimit == INT_MAX,
        "absent BuildLimit preserves the native unlimited default");
    defaults.Put_String(vehicle.Name(), "BuildLimit", "4");
    Check(vehicle.TechnoTypeClass::Read_INI(defaults) && vehicle.BuildLimit == 4,
        "rules BuildLimit is read by the real type loader");
    CCINIClass overlay;
    overlay.Put_String(vehicle.Name(), "Name", "Map overlay fixture");
    Check(vehicle.TechnoTypeClass::Read_INI(overlay) && vehicle.BuildLimit == 4,
        "an unrelated map overlay preserves the configured limit");
    overlay.Put_String(vehicle.Name(), "BuildLimit", "0");
    Check(vehicle.TechnoTypeClass::Read_INI(overlay) && vehicle.BuildLimit == 0,
        "an explicit map zero overrides the earlier limit");
    ship.Naval = true;
    plane.IsAirportBound = false;
    PositiveLimit(owner, vehicle, "vehicle");
    PositiveLimit(owner, ship, "naval vehicle");
    PositiveLimit(owner, infantry, "infantry");
    PositiveLimit(owner, plane, "non-pad aircraft");
    NegativeLimit(owner, vehicle);
    NegativeLimit(owner, infantry);
    NegativeLimit(owner, plane);

    vehicle.BuildLimit = 2;
    {
        Queue queue(owner, other);
        queue.factory.Set(*new Product(vehicle, owner, RTTI_UNIT));
        Check(queue.factory.Has_Completed() && queue.Add(vehicle) && !queue.Add(vehicle),
            "a completed product awaiting release is counted exactly once");
    }
    {
        Product owned(vehicle, owner, RTTI_UNIT);
        Queue queue(owner, other);
        Check(queue.Add(vehicle) && !queue.Add(vehicle),
            "a different current product is never subtracted from the requested type");
    }
    {
        Queue queue(owner, vehicle);
        owner.Tracking_Remove(queue.factory.Get_Object());
        Check(queue.Add(vehicle) && !queue.Add(vehicle), "an unregistered current product keeps its reservation");
    }
    vehicle.DontScore = true;
    UncountedObject(owner, vehicle);
    vehicle.DontScore = false;
    vehicle.IsInsignificant = true;
    UncountedObject(owner, vehicle);
    vehicle.IsInsignificant = false;
    vehicle.BuildLimit = 1;
    {
        Product owned(vehicle, owner, RTTI_UNIT);
        Check(owner.FUN_0050B370(&vehicle), "owned units exhaust the limit without a factory");
    }
    Check(!owner.FUN_0050B370(&vehicle), "removing the owned unit restores build availability");
    vehicle.BuildLimit = 0;
    Check(owner.FUN_0050B370(&vehicle), "explicit zero remains unbuildable");
    Check(owner.FUN_0050B370(nullptr), "null production types remain disabled");
    vehicle.BuildLimit = -2;
    owner.PUQuantity.Increment(vehicle.Fetch_Heap_ID());
    {
        Queue queue(owner, vehicle);
        Check(!queue.Add(vehicle), "lifetime production history reserves the remaining current order");
    }
    owner.PUQuantity.Clear();

    padPlane.IsAirportBound = otherPad.IsAirportBound = true;
    rules.PadAircraft.Add(&padPlane);
    rules.PadAircraft.Add(&otherPad);
    owner.AirportDocks = 8;
    padPlane.BuildLimit = 2;
    {
        Queue queue(owner, padPlane);
        Check(queue.Add(padPlane) && !queue.Add(padPlane) && queue.factory.Total(&padPlane) == 2,
            "airport aircraft respect their positive limit despite spare docks");
    }
    padPlane.BuildLimit = -2;
    {
        Queue queue(owner, padPlane);
        Check(queue.Add(padPlane) && !queue.Add(padPlane),
            "airport aircraft respect their negative lifetime limit");
    }
    padPlane.BuildLimit = 10;
    owner.AirportDocks = 2;
    {
        Queue queue(owner, otherPad);
        owner.AAQuantity.Increment(padPlane.Fetch_Heap_ID());
        Check(owner.FUN_0050B370(&padPlane), "present aircraft and other current pad types share dock capacity");
        owner.AAQuantity.Clear();
        Check(queue.Add(padPlane) && !queue.Add(padPlane), "queued pad types share the remaining dock capacity");
        Check(queue.factory.Remove_From_Queue(&padPlane) && !owner.FUN_0050B370(&padPlane),
            "cancelling a pad order restores its dock reservation");
    }
    owner.AirportDocks = 0;
    Check(owner.FUN_0050B370(&padPlane), "pad aircraft remain disabled without docks");
    padPlane.BuildLimit = 0;
    owner.AirportDocks = 8;
    Check(owner.FUN_0050B370(&padPlane), "spare docks cannot override an explicit zero limit");
    std::printf("production failures=%d\n", failures);
    return failures ? 1 : 0;
}
