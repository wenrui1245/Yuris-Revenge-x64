// SPDX-License-Identifier: GPL-3.0-or-later
// Included by drive.cpp in native x64 builds only.
namespace
{
inline bool Traffic_Enabled()
{
#ifdef YR_PATH_BENCHMARK
	return !PathBench::Traffic::original;
#else
	return true;
#endif
}

bool Ordinary_Drive_Order(FootClass* self, bool pending = false)
{
	if (self->RTTI != RTTI_UNIT || (pending ? (self->CurrentMission != MISSION_GUARD || self->MissionQueue != MISSION_MOVE)
		: self->CurrentMission != MISSION_MOVE) || self->TClass->IsTrain ||
		(self->TClass->Speed != SPEED_TRACK && self->TClass->Speed != SPEED_WHEEL))
		return false;
	auto* unit = static_cast<UnitClass*>(self);
	return !unit->Class->Harvester && !unit->Class->Weeder && !unit->IsFollowing && !unit->FollowingMe &&
		   !self->TarCom && self->NavCom && self->NavCom->Fetch_RTTI() == RTTI_CELL &&
		   !self->MegaMissionIsAttackMove();
}

bool Parking_Order(FootClass* self, bool pending)
{
	return Traffic_Enabled() && !self->Team && !self->IsOnBridge && !self->FormationSlot &&
		!self->RouteQueue.Count() && Ordinary_Drive_Order(self, pending) && !self->HasAnyLink() &&
		!static_cast<UnitClass*>(self)->AutoDeployCell;
}

bool Parking_Retry(FootClass* self)
{
#ifdef YR_PATH_BENCHMARK
	if (PathBench::Traffic::noRelief || PathBench::Traffic::noConvoy) return false;
#endif
	return Parking_Order(self, false);
}

// A hard retry is still allowed even in a fully packed queue. Space out
// subsequent searches only if no adjacent cell is free right now.
bool Boxed_In(FootClass* self)
{
	const Cell at = self->Get_Cell();
	const auto& here = Map[at];
	if (here.IsUnderBridge || here.Ramp) return false;
	for (int i = 0; i < FACING_COUNT; ++i) {
		const Cell c = Adjacent_Cell(at, FacingType(i));
		if (unsigned(c.X) >= MAP_CELL_W || unsigned(c.Y) >= MAP_CELL_H ||
			!Map.In_Local_Radar(c, true)) return false;
		auto& tile = Map[c];
		if (tile.IsUnderBridge || tile.Ramp || tile.Height != here.Height) return false;
		auto* o = tile.Cell_Occupier();
		if (!o || o == self || o->RTTI != RTTI_UNIT || !o->IsActive || o->IsInLimbo) return false;
		auto* other = static_cast<UnitClass*>(o);
		if (other->House != self->House || other->IsOnBridge) return false;
	}
	return true;
}

bool Opposite_Order(Cell c, FootClass* self, Cell step, bool deck = false, bool axial = false)
{
	if (!Map.In_Local_Radar(c, true)) return false;
	auto* o = Map[c].Cell_Occupier(deck && Map[c].IsUnderBridge);
	if (!o || o->RTTI != RTTI_UNIT || o == self) return false;
	auto* other = static_cast<UnitClass*>(o);
	if (other->House != self->House || !other->IsActive || other->IsInLimbo ||
		other->CurrentMission != MISSION_MOVE || !other->NavCom || other->NavCom->Fetch_RTTI() != RTTI_CELL)
		return false;
	Cell travel = other->NavCom->Destination_Coord().As_Cell() - c;
	if (axial && (!Ordinary_Drive_Order(other) || abs(travel.X * step.Y - travel.Y * step.X) > 2)) return false;
	return travel.X * step.X + travel.Y * step.Y < 0;
}

// Probe at most five three-cell slices, only on a potential lane change.
// A unit on the water under the bridge cannot request a lane on the deck.
bool Oncoming_Column(FootClass* self, Cell edge, Cell step, Cell right)
{
	for (int distance : {1, 4, 8, 12, 16}) {
		Cell probe = edge + Cell(step.X * (distance - 1), step.Y * (distance - 1));
		for (int i = 0; i < 3; ++i, probe = probe - right) {
			if (Opposite_Order(probe, self, step, true)) return true;
		}
	}
	return false;
}

inline bool Queue_Adjustments()
{
#ifdef YR_PATH_BENCHMARK
	return !PathBench::Traffic::prior;
#else
	return true;
#endif
}

inline bool Formation_Traffic()
{
#ifdef YR_PATH_BENCHMARK
	return !PathBench::Traffic::originalSlots;
#else
	return true;
#endif
}

inline bool Extended_Traffic()
{
#ifdef YR_PATH_BENCHMARK
	return !PathBench::Traffic::previous;
#else
	return true;
#endif
}

bool Open_Road(Cell c, int height, SpeedType speed)
{
	if (!Map.In_Local_Radar(c, true)) return false;
	const auto& t = Map[c];
	return !t.Ramp && t.Height == height && !t.IsUnderBridge && t.Passability == PASSABLE_LAND &&
		   t.Overlay == OVERLAY_NONE && Ground[t.Land_Type()].Cost[speed] > 0;
}

// A fresh, solid block of ordinary drive orders can share a single cell
// even after local click processing (e.g. replayed individual orders).
// Work from simulation state only. No local selection, vision or frame cache.
void Distribute_Parking(FootClass* self, Cell goal)
{
#ifdef YR_PATH_BENCHMARK
	if (PathBench::Traffic::noParking) return;
#endif
	if (self->HasParkingOrder() || self->IsToPathAroundBlockage || !self->House || !self->House->IsHuman ||
		self->MissionQueue != MISSION_NONE || !Parking_Order(self, false) ||
		unsigned(goal.X) >= MAP_CELL_W || unsigned(goal.Y) >= MAP_CELL_H ||
		static_cast<UnitClass*>(self)->Class->MovementRestrictedTo != LAND_NONE || self->TClass->Underwater ||
		self->TClass->Locomotor != CLSID_DriveLocomotion || self->NavCom != &Map[goal]) return;
	const Cell at = self->Get_Cell();
	// The first driver has commenced MOVE. Other members still have MOVE
	// queued behind GUARD. Include already moving neighbours in the outline
	// so a later driver cannot peel a subrectangle off a rejected group.
	const auto same = [&](Cell c) -> UnitClass* {
		if (unsigned(c.X) >= MAP_CELL_W || unsigned(c.Y) >= MAP_CELL_H || !Map.In_Local_Radar(c, true)) return nullptr;
		auto* obj = Map[c].Cell_Occupier();
		if (!obj || obj->RTTI != RTTI_UNIT || !obj->IsActive || obj->IsInLimbo) return nullptr;
		auto* u = static_cast<UnitClass*>(obj);
		return u->House == self->House && u->NavCom == &Map[goal] ? u : nullptr;
	};
	constexpr int span = 25, capacity = 512;
	const auto extent = [&](Cell step) {
		Cell c = at;
		for (int i = 0; i < span; ++i) {
			c += step;
			auto* u = same(c);
			if (!u) return i;
			if (u->MissionQueue != MISSION_MOVE || u->CurrentMission != MISSION_GUARD) return -1;
		}
		return -1;
	};
	const int left = extent(Cell(-1,0)), right = extent(Cell(1,0));
	const int w = left + right + 1;
	if (left < 0 || right < 0 || w < 2 || w > span) return;
	const int up = extent(Cell(0,-1)), down = extent(Cell(0,1));
	const int h = up + down + 1;
	if (up < 0 || down < 0 || h < 2 || h > span || w*h > capacity || w*h < 8) return;
	const Cell corner = at - Cell(left,up);
	const auto middle = [](int low, int size, int target) {
		const int mid = low + (size-1)/2;
		return mid + (size%2 == 0 && target > mid);
	};
	const Cell anchor(middle(corner.X,w,goal.X), middle(corner.Y,h,goal.Y));
	const Cell delta = goal - anchor;
	if (abs(delta.X) <= w && abs(delta.Y) <= h) return;

	struct Slot { UnitClass* unit; Cell cell; };
	Slot slots[capacity];
	const auto speed = self->TClass->Speed;
	const auto mode = self->TClass->MZone;
	const auto height = Map[goal].Height;
	if (unsigned(mode) >= MZONE_COUNT || !Open_Road(goal, height, speed)) return;
	const int zone = Map.Get_Cell_Zone(&goal, mode);
	for (int i = 0; i < w; ++i)
		if (same(corner + Cell(i,-1)) || same(corner + Cell(i,h))) return;
	for (int j = 0; j < h; ++j) {
		if (same(corner + Cell(-1,j)) || same(corner + Cell(w,j))) return;
		for (int i = 0; i < w; ++i) {
			Cell from = corner + Cell(i,j);
			auto* u = same(from);
			if (!u || u->TClass != self->TClass || u->Get_Cell() != from ||
				u->Path[0] != FACING_NONE || u->PathDelay != 0 || u->IsToPathAroundBlockage ||
				u->NavQueue.Count() || !Parking_Order(u, u != self) || u->IsInTransport ||
				u->CurrentTube >= 0 || u->In_Air() || u->IsTethered || u->Deployed || u->Deploying ||
				u->Undeploying || u->LocomotorSource || u->LocomotorTarget || u->IsUnderEMP() ||
				u->IsParalyzed() || u->IsBeingWarpedOut() || u->IsWarpingIn() ||
				!u->Locomotion || u->Locomotion->Is_Moving_Now() ||
				Coord(u->Locomotion->Destination()).As_Cell() != goal) return;
			// Ignore mobile occupants: checking distant units would expose
			// unseen traffic. Normal driving still validates every actual step.
			Cell c = from + delta;
			if (unsigned(c.X) >= MAP_CELL_W || unsigned(c.Y) >= MAP_CELL_H ||
				!Open_Road(c, height, speed) || !Map[c].Is_Clear_To_Move(speed, true, true) ||
				Map.Get_Cell_Zone(&from, mode) != zone || Map.Get_Cell_Zone(&c, mode) != zone) return;
			slots[j*w+i] = {u,c};
		}
	}
	// Translation is one-to-one. Publish only after the entire footprint
	// passed. A subsequent MOVE, STOP or load uses ordinary destinations.
	for (int i = 0; i < w*h; ++i) {
		auto* u = slots[i].unit;
		u->Assign_Destination(&Map[slots[i].cell]);
#ifdef YR_PATH_BENCHMARK
		if (PathBench::Traffic::noExchange && PathBench::Traffic::noApproach) continue;
#endif
		u->Parking = {unsigned(1 + corner.X + MAP_CELL_W*corner.Y),
			static_cast<unsigned short>(Frame), short(self->House->HeapID)};
	}
#ifdef YR_PATH_BENCHMARK
	if (PathBench::Traffic::active) PathBench::Traffic::parkingSlots += w*h;
#endif
}

// Only two idle drivers of the same dispatch may trade. Neither the
// selection nor any other car's target is consulted.
bool Exchange_Pair(FootClass* self, CellClass* next)
{
	if (next->IsUnderBridge) return false;
	auto* obj = next->Cell_Occupier();
	if (!obj || obj == self || obj->RTTI != RTTI_UNIT || !obj->IsActive || obj->IsInLimbo) return false;
	auto* peer = static_cast<UnitClass*>(obj);
	if (peer->Parking != self->Parking ||
		peer->House != self->House || peer->TClass != self->TClass || peer->Get_Cell() != next->CellID)
		return false;
	const auto ready = [](FootClass* u) {
		auto* unit = static_cast<UnitClass*>(u);
		return !unit->Deployed && !unit->Deploying && !unit->Undeploying && !u->IsAttackedByLocomotor &&
			!u->InOpenToppedTransport && !u->BunkerLinkedItem && !u->unknown_bool_6AC && Parking_Order(u,false) && u->House && int(u->House->HeapID) == u->Parking.owner &&
			u->MissionQueue == MISSION_NONE && !u->NavQueue.Count() && !u->IsToScatter && !u->IsScattering &&
			!u->IsInTransport && !u->IsTethered && u->CurrentTube < 0 && !u->LocomotorSource && !u->LocomotorTarget &&
			!u->IsUnderEMP() && !u->IsParalyzed() && !u->IsBeingWarpedOut() && !u->IsWarpingIn() &&
			u->Locomotion && !u->Locomotion->Is_Moving_Now() &&
			Coord(u->Locomotion->Head_To_Coord()).As_Cell() == u->Get_Cell() &&
			Coord(u->Locomotion->Destination()).As_Cell() == u->NavCom->Destination_Coord().As_Cell();
	};
	if (!ready(self) || !ready(peer)) return false;
	const Cell a = self->Get_Cell(), b = peer->Get_Cell();
	const Cell x = self->NavCom->Destination_Coord().As_Cell(), y = peer->NavCom->Destination_Coord().As_Cell();
	const auto distance = [](Cell from, Cell to) {
		const int dx = abs(from.X-to.X), dy = abs(from.Y-to.Y);
		return 10*(std::max)(dx,dy) + 4*(std::min)(dx,dy);
	};
	const int ax = distance(a,x), by = distance(b,y);
	const int ay = distance(a,y), bx = distance(b,x);
	// Strict improvement by at least the extra cost of one axis step
	// over a diagonal component. Never increase the worse of the two.
	if (!ax || !by || ax+by-ay-bx < 6 || (std::max)(ay,bx) > (std::max)(ax,by)) return false;
	const int height = Map[a].Height;
	const auto speed = self->TClass->Speed;
	if (!Open_Road(a,height,speed) || !Open_Road(b,height,speed) ||
		!Open_Road(x,height,speed) || !Open_Road(y,height,speed) ||
		!self->Is_In_Same_Zone(Coord(y)) || !peer->Is_In_Same_Zone(Coord(x))) return false;
	const auto order = self->Parking;
	self->Assign_Destination(&Map[y]);
	peer->Assign_Destination(&Map[x]);
	self->Parking = peer->Parking = order;
#ifdef YR_PATH_BENCHMARK
	if (PathBench::Traffic::active) {
		++PathBench::Traffic::exchanges;
		if (self->NavCom != &Map[y] || peer->NavCom != &Map[x] ||
			Coord(self->Locomotion->Destination()).As_Cell() != y || Coord(peer->Locomotion->Destination()).As_Cell() != x)
			++PathBench::Traffic::invalidExchanges;
	}
#endif
	return true;
}

bool Exchange_Parking(FootClass* self, CellClass* next)
{
	if (!self->HasParkingOrder()) return false;
#ifdef YR_PATH_BENCHMARK
	if (PathBench::Traffic::noExchange) return false;
#endif
	if (!self->NavCom || self->NavCom->Fetch_RTTI() != RTTI_CELL) return false;
	const Cell at = self->Get_Cell();
	const Cell delta = self->NavCom->Destination_Coord().As_Cell() - at;
	if (abs(delta.X) > 24 || abs(delta.Y) > 24) return false;
	if (Exchange_Pair(self, next)) return true;
	for (int i = 0; i < FACING_COUNT; ++i) {
		const Cell c = Adjacent_Cell(at, FacingType(i));
		if (c != next->CellID && unsigned(c.X) < MAP_CELL_W && unsigned(c.Y) < MAP_CELL_H &&
			Map.In_Local_Radar(c,true) && Exchange_Pair(self,&Map[c])) return true;
	}
	return false;
}

void Short_Prefix(FootClass* self, FacingType first, FacingType second, FacingType third)
{
	self->Path[0] = first;
	self->Path[1] = second;
	self->Path[2] = third;
	self->Path[3] = FACING_NONE;
}

bool Parallel_File(FootClass* self, Cell at, Cell step, Cell delta)
{
	const Cell right(-step.Y, step.X);
	const auto file = [&](Cell c) {
		if (!Map.In_Local_Radar(c, true)) return false;
		auto* o = Map[c].Cell_Occupier();
		if (!o || o->RTTI != RTTI_UNIT) return false;
		auto* peer = static_cast<UnitClass*>(o);
		if (peer->House != self->House || !peer->IsActive || peer->IsInLimbo || peer->IsOnBridge ||
			!Ordinary_Drive_Order(peer))
			return false;
		const Cell diff = peer->NavCom->Destination_Coord().As_Cell() - (c + delta);
		return diff.X * right.X + diff.Y * right.Y == 0 && abs(diff.X * step.X + diff.Y * step.Y) <= abs(step.X) + abs(step.Y);
	};
	return file(at - right) || file(at + right);
}

// A* can weave into adjacent files around transient occupancy. Keep the
// heading only on a uniform, open lane. Never override a hard retry.
FacingType Straight_Prefix(FootClass* self, Cell at, Cell delta, FacingType planned, FacingType forward)
{
	if ((planned == forward && self->Path[1] == forward && self->Path[2] == forward) ||
		!Ordinary_Drive_Order(self))
		return planned;
	const Cell step = Adjacent_Cell(at, forward) - at;
	const int height = Map[at].Height;
	const auto speed = self->TClass->Speed;
	const auto land = Map[at].Land_Type();
	constexpr int horizon = 12;
	static_assert(CONQUER_PATH_MAX > horizon);
	const bool diagonal = step.X && step.Y;
	const int length = (std::min)(horizon, abs(step.X ? delta.X : delta.Y));
	// A lone column must remain free to overtake.
	if (!diagonal && !Parallel_File(self, at, step, delta)) return planned;
	bool parallel = false;
	Cell c = at;
	for (int i = 0; i < length; ++i) {
		const Cell dest = c + step;
		if (!Open_Road(dest, height, speed) || Map[dest].Land_Type() != land ||
			(diagonal && (!Open_Road(Cell(c.X, dest.Y), height, speed) || !Open_Road(Cell(dest.X, c.Y), height, speed))))
			return planned;
		if (auto* obj = Map[dest].Cell_Occupier()) {
			if (obj->RTTI != RTTI_UNIT) return planned;
			auto* lead = static_cast<UnitClass*>(obj);
			if (lead->House != self->House || !lead->IsActive || lead->IsInLimbo || lead->IsOnBridge ||
				!lead->NavCom || lead->NavCom->Fetch_RTTI() != RTTI_CELL) return planned;
			const Cell diff = lead->NavCom->Destination_Coord().As_Cell() - dest - delta;
			if (abs(diff.X) > 3 || abs(diff.Y) > 3 || diff.X * step.Y != diff.Y * step.X) return planned;
			parallel = true;
		}
		c = dest;
	}
	// A free diagonal needs evidence of formation traffic alongside
	// or immediately behind, even when we are the lead vehicle.
	if (!parallel) {
		if (!diagonal && planned != forward) return planned;
		if (diagonal && !Parallel_File(self, at, step, delta)) {
			const Cell rear = at - step;
			if (!Map.In_Local_Radar(rear, true)) return planned;
			auto* o = Map[rear].Cell_Occupier();
			if (!o || o->RTTI != RTTI_UNIT) return planned;
			auto* follower = static_cast<UnitClass*>(o);
			if (!follower->IsActive || follower->IsInLimbo || follower->House != self->House ||
				!Ordinary_Drive_Order(follower) || follower->NavCom->Destination_Coord().As_Cell() != Cell(rear + delta))
				return planned;
			// The lead vehicle can be the first to turn for a bank beyond
			// this prefix. A rear neighbour is not a reason to defer it.
			const int look = (std::min)(2 * horizon, abs(delta.X));
			for (int i = length + 1; i <= look; ++i) {
				if (!YR::BankPath::banks.Dry(at.X + i * step.X, at.Y + i * step.Y)) return planned;
			}
		}
	}
	const Cell goal = at + delta;
	if (!YR::BankPath::banks.OpenDestination(goal.X, goal.Y)) return planned;
	// Discard the old suffix, whose start no longer matches the prefix.
	for (int i = 0; i < length; ++i) self->Path[i] = forward;
	self->Path[length] = FACING_NONE;
	return forward;
}

// Defer the diagonal merge only while another file is heading for the
// same destination. Leave room for every required diagonal step.
bool Convoy_Prefix(FootClass* self, Cell at, Cell goal, FacingType forward)
{
#ifdef YR_PATH_BENCHMARK
	if (PathBench::Traffic::noConvoy) return false;
#endif
	if (self->Team || self->IsOnBridge || self->IsToPathAroundBlockage ||
		!Ordinary_Drive_Order(self) || self->NavCom->Destination_Coord().As_Cell() != goal)
		return false;
	const Cell step = Adjacent_Cell(at, forward) - at;
	const Cell side(-step.Y, step.X);
	bool parked = self->HasParkingOrder();
	// Leave the final approach to the normal pathfinder. Cars may
	// need to change files to reach their own individual destinations.
	if (parked && (std::max)(abs(at.X-goal.X),abs(at.Y-goal.Y)) < 24) return false;
#ifdef YR_PATH_BENCHMARK
	parked = parked && !PathBench::Traffic::noApproach;
#endif
	const auto peer = [&](ObjectClass* o) {
		if (!o || o->RTTI != RTTI_UNIT || o == self) return false;
		auto* u = static_cast<UnitClass*>(o);
		if (u->House != self->House || !u->IsActive || u->IsInLimbo || u->Team || u->IsOnBridge) return false;
		if (parked && u->Parking == self->Parking)
			return Ordinary_Drive_Order(u, u->MissionQueue == MISSION_MOVE);
		return Ordinary_Drive_Order(u) && u->NavCom->Destination_Coord().As_Cell() == goal;
	};
	const auto alongside = [&](Cell c) {
		return unsigned(c.X) < MAP_CELL_W && unsigned(c.Y) < MAP_CELL_H &&
			Map.In_Local_Radar(c, true) && peer(Map[c].Cell_Occupier());
	};
	if (!alongside(at + side) && !alongside(at - side)) return false;
	// Rejoin the exact A* suffix. Only reorder a uniform forward run.
	// Cancel opposite diagonals rather than adding more turns or distance.
	constexpr int horizon = 18;
	static_assert(CONQUER_PATH_MAX > horizon);
	int drift = 0;
	for (int i = 0; i < horizon; ++i) {
		const auto dir = self->Path[i];
		if (unsigned(dir) >= FACING_COUNT) return false;
		const int d = (dir - forward + 1 + 8) & 7;
		if (d > 2) return false;
		drift += d - 1;
	}
	const int straight = horizon - abs(drift);
	if (straight < 3) return false;
	const auto bend = FacingType((forward + (drift > 0 ? 1 : 7)) & 7);
	const auto height = Map[at].Height;
	const auto speed = self->TClass->Speed;
	const auto land = Map[at].Land_Type();
	const auto open = [&](Cell c) {
		if (unsigned(c.X) >= MAP_CELL_W || unsigned(c.Y) >= MAP_CELL_H ||
			!Open_Road(c, height, speed) || Map[c].Land_Type() != land) return false;
		auto* o = Map[c].Cell_Occupier();
		return !o || peer(o);
	};
	Cell c = at;
	for (int i = 0; i < horizon; ++i) {
		const Cell dest = Adjacent_Cell(c, i < straight ? forward : bend);
		if (!open(dest) || (i >= straight && (!open(Cell(c.X, dest.Y)) || !open(Cell(dest.X, c.Y)))))
			return false;
		c = dest;
	}
	for (int i = 0; i < horizon; ++i) self->Path[i] = i < straight ? forward : bend;
#ifdef YR_PATH_BENCHMARK
	if (PathBench::Traffic::profile) ++PathBench::Traffic::merges;
	if (parked && PathBench::Traffic::active) ++PathBench::Traffic::approaches;
#endif
	return true;
}

// Look for a short water obstruction ahead of a straight parking file.
// Keep separate lanes around it, returning exactly to the original file.
bool Parking_Bank(FootClass* self, Cell at, int remaining, FacingType forward)
{
	if (!self->HasParkingOrder() || self->IsOnBridge || self->IsToPathAroundBlockage) return false;
#ifdef YR_PATH_BENCHMARK
	if (PathBench::Traffic::noApproach) return false;
#endif
	constexpr int look = 14, width = 3, depth = 6;
	static_assert(look + depth + width < CONQUER_PATH_MAX);
	if (remaining < look + depth + width) return false;
	const Cell step = Adjacent_Cell(at,forward) - at;
	const Cell side(-step.Y,step.X);
	const Cell edge = at + Cell(look*step.X,look*step.Y);
	const auto water = [](Cell c) {
		return !YR::BankPath::banks.Dry(c.X,c.Y) && unsigned(c.X) < MAP_CELL_W && unsigned(c.Y) < MAP_CELL_H &&
			Map.In_Local_Radar(c,true) && !Map[c].IsUnderBridge && Map[c].Land_Type() == LAND_WATER;
	};
	if (!water(edge) || water(edge-step) || !Parking_Order(self,false) ||
		Ground[LAND_WATER].Cost[self->TClass->Speed] > 0) return false;
	int sign = 0;
	for (int d = 1; d <= width; ++d) {
		const Cell offset(side.X*d,side.Y*d);
		// Prefer the left bank on ties, relative to the travel direction.
		if (!water(edge-offset)) { sign = -1; break; }
		if (!water(edge+offset)) { sign = 1; break; }
	}
	if (!sign) return false;
	const int height = Map[at].Height;
	const auto speed = self->TClass->Speed;
	const auto open = [&](Cell c) {
		return unsigned(c.X) < MAP_CELL_W && unsigned(c.Y) < MAP_CELL_H &&
			Open_Road(c,height,speed) && Map[c].Is_Clear_To_Move(speed,true,true);
	};
	const auto out = FacingType((forward + sign + 8) & 7);
	const auto back = FacingType((forward - sign + 8) & 7);
	const int n = look + depth + width;
	Cell c = at;
	for (int i = 0; i < n; ++i) {
		const auto dir = i < width ? out : i < n-width ? forward : back;
		const Cell dest = Adjacent_Cell(c,dir);
		if (!open(dest) || (dir != forward && (!open(Cell(c.X,dest.Y)) || !open(Cell(dest.X,c.Y))))) return false;
		c = dest;
	}
	for (int i = 0; i < n; ++i) self->Path[i] = i < width ? out : i < n-width ? forward : back;
	self->Path[n] = FACING_NONE;
#ifdef YR_PATH_BENCHMARK
	if (PathBench::Traffic::active) ++PathBench::Traffic::approaches;
#endif
	return true;
}

// Recognize a one- or three-wide causeway or an intact elevated bridge. Keep the
// destination and run all normal turn, occupancy and reservation checks.
FacingType Crossing_Lane(FootClass* self, FacingType planned, Cell goal)
{
	if (planned < FACING_N || planned >= FACING_COUNT || self->RTTI != RTTI_UNIT ||
		self->CurrentMission != MISSION_MOVE ||
		(self->TClass->Speed != SPEED_TRACK && self->TClass->Speed != SPEED_WHEEL))
		return planned;
	const Cell at = self->Get_Cell();
	const Cell delta = goal - at;
	if (Formation_Traffic() && abs(delta.X) == abs(delta.Y) && abs(delta.X) >= 3 &&
		!self->IsOnBridge && (!self->IsToPathAroundBlockage || self->BlockagePathDelay > 0))
		return Straight_Prefix(self, at, delta, planned,
			delta.X > 0 ? (delta.Y > 0 ? FACING_SE : FACING_NE) : (delta.Y > 0 ? FACING_SW : FACING_NW));
	const bool eastWest = abs(delta.X) > abs(delta.Y);
	const int remaining = abs(eastWest ? delta.X : delta.Y);
	const auto forward = eastWest ? (delta.X > 0 ? FACING_E : FACING_W) : (delta.Y > 0 ? FACING_S : FACING_N);
	const int lateral = abs(eastWest ? delta.Y : delta.X);
	if (!lateral && Parking_Bank(self,at,remaining,forward)) return self->Path[0];
	if (remaining - lateral >= 16 && ((planned - forward + 1 + 8) & 7) <= 2 &&
		(planned != forward || self->Path[1] != forward || self->Path[2] != forward) &&
		Convoy_Prefix(self, at, goal, forward)) return forward;
	if (remaining < (Queue_Adjustments() ? 3 : 8) || lateral > 2) return planned;
	if (Formation_Traffic() && remaining >= 3 && (eastWest ? delta.Y : delta.X) == 0 &&
		!self->IsOnBridge && !self->IsToPathAroundBlockage)
		planned = Straight_Prefix(self, at, delta, planned, forward);
	if (((planned - forward + 1 + 8) & 7) > 2) return planned;
	const Cell step = Adjacent_Cell(at, forward) - at;
	const Cell right(-step.Y, step.X);
	const Cell row = at + step;
	const auto water = [](Cell c) {
		return !YR::BankPath::banks.Dry(c.X, c.Y) && Map.In_Local_Radar(c, true) &&
			   Map[c].Land_Type() == LAND_WATER && !Map[c].IsUnderBridge;
	};
	if (unsigned(row.X) >= MAP_CELL_W || unsigned(row.Y) >= MAP_CELL_H) return planned;
	// After one straight step the route may cut out and immediately
	// return to the same file. Keep its endpoint and suffix intact.
	const auto bend = self->Path[1];
	if (Queue_Adjustments() && planned == forward && bend != forward && unsigned(bend) < FACING_COUNT &&
		((bend - forward + 1 + 8) & 7) <= 2 && self->Path[2] == FacingType((2 * forward - bend + 8) & 7) &&
		!self->IsToPathAroundBlockage && !self->IsOnBridge &&
		self->PrimaryFacing.Current().As_Dir8() == forward && Ordinary_Drive_Order(self) &&
		Open_Road(row, Map[at].Height, self->TClass->Speed) &&
		Open_Road(row + step, Map[at].Height, self->TClass->Speed)) {
		const auto inFile = [&](ObjectClass* o) {
			if (!o || o->RTTI != RTTI_UNIT || o == self) return false;
			auto* lead = static_cast<UnitClass*>(o);
			return lead->House == self->House && lead->TClass == self->TClass && lead->IsActive &&
				   !lead->IsInLimbo && !lead->IsOnBridge && lead->Path[0] == forward &&
				   lead->Path[1] == forward && Ordinary_Drive_Order(lead) && lead->Locomotion->Is_Moving();
		};
		if (inFile(Map[row].Cell_Occupier())) {
			auto* next = Map[row + step].Cell_Occupier();
			if (!next || inFile(next)) self->Path[1] = self->Path[2] = forward;
		}
	}
	// The dry index only rejects a completely dry, non-bridge approach.
	if (YR::BankPath::banks.Dry(row.X - right.X, row.Y - right.Y) &&
		YR::BankPath::banks.Dry(row.X - 2 * right.X, row.Y - 2 * right.Y) &&
		YR::BankPath::banks.Dry(row.X + right.X, row.Y + right.Y) && !Map[row].IsUnderBridge &&
		YR::BankPath::banks.Dry(at.X + right.X, at.Y + right.Y))
		return planned;
	if (!Map.In_Local_Radar(row, true)) return planned;
	const bool deck = Map[row].IsUnderBridge;
	if (Queue_Adjustments() && !deck && !self->IsOnBridge && Ordinary_Drive_Order(self) &&
		Ground[LAND_WATER].Cost[self->TClass->Speed] <= 0) {
		const auto speed = self->TClass->Speed;
		const auto h = Map[at].Height;
		const auto narrow = [&](Cell c) {
			return water(c - right) && water(c + right) && Open_Road(c, h, speed);
		};
		const Cell entry = Adjacent_Cell(at, planned);
		// Destination changes and advancing to the next cell reset the
		// existing blockage state. A stalled peer must not renew our wait.
		const bool canWait =
			Rule->BlockagePathDelay > 0 && (!self->IsToPathAroundBlockage || self->BlockagePathDelay > 0);
		constexpr int shortWait = 480;
		const auto yield = [&](int maxCrossingWait) {
			if (!self->IsToPathAroundBlockage) {
				self->IsToPathAroundBlockage = true;
				// A crossing takes longer than the local obstacle retry.
				// Bound a single wait even if the opponent becomes stuck.
				self->BlockagePathDelay = maxCrossingWait;
			}
			return FACING_NONE;
		};
		const bool inside = canWait && narrow(at);
		if (Formation_Traffic() && canWait && planned != forward && (eastWest ? delta.Y : delta.X) == 0 &&
			water(row) && Open_Road(entry, h, speed)) {
			// At the shoulder of a three-cell entrance the straight file
			// has priority over traffic merging diagonally from the bank.
			const Cell inward = entry - row;
			const Cell edge = entry + inward + inward;
			if (Open_Road(entry + inward, h, speed) && Open_Road(edge, h, speed) && water(edge + inward) &&
				water(row + step) && water(edge + inward + step)) {
				const Cell parallel = at + inward;
				const Cell reverse(-step.X, -step.Y);
				if (Opposite_Order(parallel, self, reverse) || Opposite_Order(parallel - step, self, reverse))
					return yield(160);
			}
		}
		if (canWait && !inside && narrow(entry)) {
			// Traffic already inside goes first. For simultaneous arrivals
			// at an empty passage the positive map direction wins the tie.
			// Recheck a long passage every fourth frame during the long
			// portion of the wait. Never defer a changed order.
			const int left = self->BlockagePathDelay;
			if (Extended_Traffic() && self->IsToPathAroundBlockage && left > shortWait &&
				left > Rule->BlockagePathDelay && (left & 3))
				return FACING_NONE;
			Cell c = entry;
			for (int n = 0; n < (Extended_Traffic() ? 64 : 24); ++n, c = c + step) {
				const int wait = n < 24 ? shortWait : 2 * shortWait;
				if (n && !narrow(c)) {
					if ((step.X + step.Y) < 0 &&
						(Opposite_Order(c, self, step) || Opposite_Order(c + step, self, step))) {
						// A close follower belongs to the convoy already inside.
						// Only break a tie after ruling out opposing traffic in the lane.
						const Cell reverse(-step.X, -step.Y);
						if (!Extended_Traffic() || (!Opposite_Order(entry, self, reverse) &&
													(n < 2 || !Opposite_Order(entry + step, self, reverse))))
							return yield(wait);
					}
					break;
				}
				if (Opposite_Order(c, self, step)) return yield(wait);
			}
		}
		// At a single-cell crossroads, let the horizontal queue clear
		// first. Only wait on a vehicle in the junction or one cell away.
		if (Extended_Traffic() && inside && !eastWest && planned == forward && !narrow(row) &&
			narrow(row + step) && Open_Road(row, h, speed) && Open_Road(row - right, h, speed) &&
			Open_Road(row + right, h, speed)) {
			const Cell reverse(-right.X, -right.Y);
			if (Opposite_Order(row, self, right, false, true) ||
				Opposite_Order(row, self, reverse, false, true) ||
				Opposite_Order(row + right, self, right, false, true) ||
				Opposite_Order(row - right, self, reverse, false, true))
				return yield(120);
		}
		if (inside && !narrow(row) && Opposite_Order(row, self, step)) {
			const auto first = row + right;
			if (Open_Road(first, h, speed) && Open_Road(first + step, h, speed) &&
				Open_Road(first + step + step, h, speed)) {
				if (Map[first].Cell_Occupier()) return yield(shortWait);
				const auto turn = FacingType((forward + 1) % FACING_COUNT);
				Short_Prefix(self, turn, forward, forward);
				return turn;
			}
		}
	}

	if (remaining < 8) return planned;
	int shift;
	if (deck) {
		const auto& tile = Map[row];
		if (!tile.IsBridgeTraversable || tile.IsBridgeEastWest != eastWest ||
			(!self->IsOnBridge && Map[at].Height != tile.Height + BRIDGE_CELL_HEIGHT) ||
			(!tile.IsBridgeDeck && !tile.BridgeDeckCell))
			return planned;
		const auto center = tile.Get_Bridge_Deck_CellClass()->CellID;
		const Cell offset = center - row;
		shift = 1 + offset.X * right.X + offset.Y * right.Y;
		if (unsigned(shift) > 2) return planned;
	} else if (water(row - right))
		shift = 2;
	else if (water(row - right - right))
		shift = 1;
	else if (water(row + right))
		shift = 0;
	else
		return planned;
	const Cell edge = shift == 2 ? row + right + right : shift == 1 ? row + right : row;
	if ((!deck && (!water(edge + right) || !water(edge - right - right - right) ||
				   !water(edge + right + step) || !water(edge - right - right - right + step))) ||
		!Ordinary_Drive_Order(self) || (self->IsToPathAroundBlockage && self->BlockagePathDelay == 0))
		return planned;
	const auto lane = [&](Cell c) {
		if (!Map.In_Local_Radar(c, true)) return false;
		const auto& t = Map[c];
		if (deck)
			return t.IsUnderBridge && t.IsBridgeTraversable && t.IsBridgeEastWest == eastWest &&
				   t.Height == Map[row].Height;
		return Ground[LAND_WATER].Cost[self->TClass->Speed] <= 0 && !t.Ramp && t.Height == Map[at].Height &&
			   !t.IsUnderBridge && t.Passability == PASSABLE_LAND && t.Overlay == OVERLAY_NONE &&
			   Ground[t.Land_Type()].Cost[self->TClass->Speed] > 0;
	};
	if (!lane(edge - right - right) || !lane(edge - right) || !lane(edge) || !lane(edge + step) ||
		!lane(edge + step + step))
		return planned;
	const auto turn = FacingType((forward + 1) % FACING_COUNT);
	const auto first = shift ? turn : forward;
	const auto second = shift == 2 ? turn : forward;
	if (planned != first || self->Path[1] != second) {
		auto* blocker = Map[Adjacent_Cell(at, first)].Cell_Occupier(deck);
		if (blocker && (blocker->RTTI != RTTI_UNIT || static_cast<UnitClass*>(blocker)->House != self->House ||
						!static_cast<UnitClass*>(blocker)->NavCom))
			return planned;
		if (!Oncoming_Column(self, edge, step, right)) return planned;
		// Do not splice a shifted start onto a stale suffix. The driver
		// requests a fresh route as this short local prefix runs out.
		Short_Prefix(self, first, second, forward);
	}
	return first;
}

// Do not let a follower route around the head of its own queue into
// an occupied one-cell passage. Only invoked on a hard retry.
bool Queued_At_Mouth(FootClass* self, Cell probe, FacingType facing)
{
	if (facing < 0 || facing >= FACING_COUNT || (facing & 1) || self->IsOnBridge ||
		Ground[LAND_WATER].Cost[self->TClass->Speed] > 0)
		return false;
	const Cell step = Adjacent_Cell(probe, facing) - probe;
	const Cell right(-step.Y, step.X);
	const auto channel = [&](Cell c) {
		return !YR::BankPath::banks.Dry(c.X - right.X, c.Y - right.Y) &&
			   !YR::BankPath::banks.Dry(c.X + right.X, c.Y + right.Y) && Map.In_Local_Radar(c - right, true) &&
			   Map.In_Local_Radar(c + right, true) && Map[c - right].Land_Type() == LAND_WATER &&
			   Map[c + right].Land_Type() == LAND_WATER && !Map[c].IsUnderBridge;
	};
	for (int n = 0; n < 8; ++n, probe = probe + step) {
		if (!Map.In_Local_Radar(probe, true)) return false;
		auto* o = Map[probe].Cell_Occupier();
		if (!o || o->RTTI != RTTI_UNIT) return false;
		auto* front = static_cast<UnitClass*>(o);
		if (front->House != self->House || !front->IsActive || front->IsInLimbo || front->Path[0] != facing ||
			!Ordinary_Drive_Order(front))
			return false;
		const Cell entry = probe + step;
		if (Extended_Traffic() && channel(probe)) {
			if (channel(entry)) continue;
			if (!channel(entry + step)) return false;
		} else if (!channel(entry))
			continue;
		// The head already checked the whole passage. Do not repeat
		// the cross-section search for every follower.
		if (!front->IsToPathAroundBlockage || front->BlockagePathDelay <= 0) return false;
		self->PathDelay = 4;
		return true;
	}
	return false;
}

// Faster vehicles may pass on open ground. Probe at most three cross
// sections when a different vehicle type blocks a straight move.
bool Mixed_Queue(FootClass* self, UnitClass* front, FacingType facing)
{
	if (!Extended_Traffic() || unsigned(facing) >= FACING_COUNT || (facing & 1) ||
		Ground[LAND_WATER].Cost[self->TClass->Speed] > 0)
		return false;
	const Cell at = self->Get_Cell();
	const Cell step = Adjacent_Cell(at, facing) - at;
	const Cell right(-step.Y, step.X);
	const auto& banks = YR::BankPath::banks;
	const Cell delta = self->NavCom->Destination_Coord().As_Cell() - at;
	if (Formation_Traffic() && front->NavCom->Destination_Coord().As_Cell() == at + delta + step &&
		!self->IsOnBridge && delta.X * right.X + delta.Y * right.Y == 0) {
		// Do not overtake through a neighbouring file with parallel slots.
		if (Parallel_File(self, at, step, delta)) return true;
	}
	const int remaining = delta.X * step.X + delta.Y * step.Y;
	for (int distance : {0, 8, 16}) {
		if (distance > remaining) break;
		const Cell c = at + Cell(step.X * distance, step.Y * distance);
		if (banks.Dry(c.X - right.X, c.Y - right.Y) || banks.Dry(c.X + right.X, c.Y + right.Y)) continue;
		if (Map.In_Local_Radar(c - right, true) && Map.In_Local_Radar(c + right, true) &&
			Map[c - right].Land_Type() == LAND_WATER && Map[c + right].Land_Type() == LAND_WATER &&
			Open_Road(c, Map[at].Height, self->TClass->Speed))
			return true;
	}
	return false;
}

// When a common destination funnels several files together, the next
// vehicle can legitimately turn across our heading. Only wait downhill
// toward the same cell, within the original blockage deadline.
bool Shared_Goal_Queue(FootClass* self, UnitClass* front, CellClass* next, int elapsed)
{
#ifdef YR_PATH_BENCHMARK
	if (PathBench::Traffic::noConvoy) return false;
#endif
	if (elapsed >= 60 || self->IsOnBridge || next->IsUnderBridge || self->Team || front->Team ||
		!Ordinary_Drive_Order(front)) return false;
	const Cell goal = self->NavCom->Destination_Coord().As_Cell();
	if (front->NavCom->Destination_Coord().As_Cell() != goal) return false;
	const Cell at = self->Get_Cell();
	const Cell delta = goal - at;
	const Cell step = next->CellID - at;
	if ((abs(delta.X) <= 4 && abs(delta.Y) <= 4) ||
		delta.X * step.X + delta.Y * step.Y <= 1) return false;
#ifdef YR_PATH_BENCHMARK
	if (PathBench::Traffic::profile) ++PathBench::Traffic::deferred;
#endif
	return true;
}

bool Follow_Departing_Unit(FootClass* self, CellClass* next, FacingType facing)
{
	// Use the existing blockage clock. Never extend it on a repeated check.
	const int left = self->BlockagePathDelay;
	if (left == 0 && Rule->BlockagePathDelay > 0 && Queue_Adjustments() && Ordinary_Drive_Order(self) &&
		Queued_At_Mouth(self, next->CellID, facing))
		return true;
	if (left <= 0 || left > Rule->BlockagePathDelay ||
		(!Queue_Adjustments() && Rule->BlockagePathDelay - left >= 10) || !Ordinary_Drive_Order(self))
		return false;

	// Inspect just the first occupant of the correct layer. A reserved bit
	// alone cannot establish who is moving or in which direction.
	auto* object = next->Cell_Occupier(self->IsOnBridge);
	if (!object || object->RTTI != RTTI_UNIT || object == self) return false;
	auto* front = static_cast<UnitClass*>(object);
	if (front->House != self->House || !front->IsActive || front->IsInLimbo ||
		front->IsOnBridge != self->IsOnBridge || front->Class->IsTrain)
		return false;
	if (Shared_Goal_Queue(self, front, next, Rule->BlockagePathDelay - left)) return true;
	if (Formation_Traffic() && !self->IsOnBridge && !next->IsUnderBridge &&
		Rule->BlockagePathDelay - left < 60 && front->Path[0] == facing &&
		(front->PrimaryFacing.Is_Rotating() || front->PrimaryFacing.Current().As_Dir8() != facing) &&
		Ordinary_Drive_Order(front)) {
		const Cell at = self->Get_Cell();
		const Cell delta = self->NavCom->Destination_Coord().As_Cell() - at;
		const Cell step = next->CellID - at;
		const Cell goal = at + delta;
		if (front->NavCom->Destination_Coord().As_Cell() == Cell(next->CellID + delta) &&
			delta.X * step.Y == delta.Y * step.X && ((step.X && step.Y) || Parallel_File(self, at, step, delta)) &&
			YR::BankPath::banks.OpenDestination(goal.X, goal.Y))
			return true;
	}
	if (front->PrimaryFacing.Is_Rotating() ||
		front->PrimaryFacing.Current().As_Dir8() != facing)
		return false;
	if (Queue_Adjustments() && Rule->BlockagePathDelay - left < 60 && !self->IsOnBridge &&
		!next->IsUnderBridge && front->Path[0] == facing && front->Path[1] == facing &&
		Ordinary_Drive_Order(front) && (front->TClass == self->TClass || Mixed_Queue(self, front, facing)))
		return true;
	if (Rule->BlockagePathDelay - left >= 10 || !front->Locomotion->Is_Moving_Now()) return false;
	const Coord head = front->Locomotion->Head_To_Coord();
	return head.As_Cell() == Adjacent_Cell(next->CellID, facing);
}
} // namespace
