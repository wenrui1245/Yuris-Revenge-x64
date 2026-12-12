// SPDX-License-Identifier: GPL-3.0-or-later
// Include at file scope after native game headers.
#include "crc.h"

namespace YR::Tests {
struct DeployCursor {
    struct OneCell final : BuildingTypeClass {
        OneCell() : BuildingTypeClass("F06DEPLOY") {}
        Cell const *Occupy_List(bool = false) const override {
            static Cell const foundation[] = {Cell(0,0), REFRESH_EOL};
            return foundation;
        }
    };
    static void Run(void (*check)(bool,const char *), HouseClass &owner)
    {
        const auto oldRect = Map.PlayRect;
        const auto oldDebug = Debug_Map;
        const auto oldInit = ScenarioInit;
        const auto oldSession = Session.Type;
        const auto oldCost = Ground[LAND_CLEAR].Cost[SPEED_TRACK];
        const int oldLength = Map.Array.Length();
        constexpr int slot = 20 + 20 * MAP_CELL_W;
        if (oldLength <= slot) Map.Array.Resize(slot+1);
        auto *oldCell = oldLength > slot ? Map.Array[slot] : nullptr;
        CellClass tile;
        tile.CellID = Cell(20,20);
        tile.Land = LAND_CLEAR;
        tile.Overlay = OVERLAY_NONE;
        tile.Ramp = 0;
        tile.Height = 0;
        tile.IsMapped = false;
        Map.Array[slot] = &tile;
        Map.PlayRect = Rect(0,0,20,30);
        Debug_Map = true;
        ScenarioInit = 0;
        Session.Type = GAME_NORMAL;
        Ground[LAND_CLEAR].Cost[SPEED_TRACK] = 1;
        UnitTypeClass unitType("F06MCV");
        OneCell foundation;
        foundation.Speed = SPEED_TRACK;
        auto make = []<class T>() { return new (new unsigned char[sizeof(T)]{}) T(NoInitClass()); };
        auto *self = make.operator()<UnitClass>();
        auto *other = make.operator()<UnitClass>();
        auto *building = make.operator()<BuildingClass>();
        self->Class = other->Class = &unitType;
        self->House = other->House = building->House = &owner;
        building->Class = &foundation;
        self->AbstractFlags = other->AbstractFlags = building->AbstractFlags = 7;
        self->Position = other->Position = building->Position = Coord(tile.CellID);
        self->Position.Z = other->Position.Z = Map.Get_Height_GL(self->Position);
        self->IsOccupyingCell = other->IsOccupyingCell = true;
        self->IsOnBridge = other->IsOnBridge = false;
        tile.IsUnderBridge = false;
        tile.OccupierPtr = self;
        tile.Flag.Composite = 0x20;
        auto digest = [&] {
            CRCEngine crc;
            crc(&tile, sizeof(tile)); crc(self,sizeof(*self)); crc(other,sizeof(*other));
            return crc();
        };
        // The former cursor path calls Mark UP/DOWN, which in turn removes
        // and reinserts cell occupiers. Exercise those native operations with
        // another vehicle before self, so the destructive side effect is visible.
        tile.OccupierPtr = other;
        other->Next = self;
        const auto legacyBefore = digest();
        tile.Occupy_Up(self);
        check(tile.OccupierPtr == other && !tile.Flag.Occupy.Vehicle,
            "F06 legacy cursor removal clears the vehicle bit despite another occupier");
        tile.Occupy_Down(self);
        check(legacyBefore != digest() && tile.OccupierPtr == self && self->Next == other,
            "F06 legacy cursor reinsertion changes the cell chain and state CRC");
        tile.OccupierPtr = other;
        other->Next = self;
        self->Next = nullptr;
        const auto blockedBefore = digest();
        check(!foundation.Legal_Placement_Except(tile.CellID,nullptr,self) && blockedBefore == digest() &&
            tile.OccupierPtr == other && other->Next == self && tile.Flag.Occupy.Vehicle,
            "F06 read-only cursor rejects another occupier without legacy state corruption");
        tile.OccupierPtr = self;
        other->Next = nullptr;
        const auto before = digest();
        check(!foundation.Legal_Placement(tile.CellID,nullptr) &&
            foundation.Legal_Placement_Except(tile.CellID,nullptr,self),
            "F06 deployment cursor ignores its own vehicle without allowing ordinary placement");
        check(before == digest() && tile.OccupierPtr == self && !self->Next && tile.Flag.Composite == 0x20,
            "F06 deployment placement query leaves cell and object CRC and occupation unchanged");
        self->Next = other;
        check(!foundation.Legal_Placement_Except(tile.CellID,nullptr,self) && self->Next == other,
            "F06 deployment cursor preserves another vehicle in the same cell chain");
        self->Next = building;
        check(!foundation.Legal_Placement_Except(tile.CellID,nullptr,self),
            "F06 deployment cursor keeps an overlapping building as an obstacle");
        self->Next = nullptr;
        tile.Flag.Composite = 0x21;
        check(!foundation.Legal_Placement_Except(tile.CellID,nullptr,self),
            "F06 deployment cursor cannot discard infantry reservation bits");
        tile.Flag.Composite = 0x20;
        self->IsOccupyingCell = false;
        const auto reservationBefore = digest();
        check(!foundation.Legal_Placement_Except(tile.CellID,nullptr,self) &&
            reservationBefore == digest() && tile.Flag.Occupy.Vehicle,
            "F06 a non-occupying deployer cannot discard a vehicle reservation");
        self->IsOccupyingCell = true;
        self->IsOnBridge = true;
        check(!foundation.Legal_Placement_Except(tile.CellID,nullptr,self),
            "F06 bridge deployer cannot discard ground vehicle reservation bits");
        self->IsOnBridge = false;
        Ground[LAND_CLEAR].Cost[SPEED_TRACK] = 0;
        check(!foundation.Legal_Placement_Except(tile.CellID,nullptr,self),
            "F06 deployment exclusion retains terrain movement restrictions");
        Ground[LAND_CLEAR].Cost[SPEED_TRACK] = 1;
        foundation.Speed = SPEED_NONE;
        tile.Ramp = 1;
        check(!foundation.Legal_Placement_Except(tile.CellID,nullptr,self),
            "F06 deployment exclusion retains ordinary ramp building restrictions");
        tile.OccupierPtr = nullptr;
        self->Next = nullptr;
        Technos.Delete(self); Technos.Delete(other); Technos.Delete(building);
        delete [] reinterpret_cast<unsigned char*>(self);
        delete [] reinterpret_cast<unsigned char*>(other);
        delete [] reinterpret_cast<unsigned char*>(building);
        Map.Array[slot] = oldCell;
        if (oldLength <= slot) Map.Array.Resize(oldLength);
        Ground[LAND_CLEAR].Cost[SPEED_TRACK] = oldCost;
        Map.PlayRect = oldRect;
        Debug_Map = oldDebug;
        ScenarioInit = oldInit;
        Session.Type = oldSession;
    }
};
}
