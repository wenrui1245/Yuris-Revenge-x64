// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "tiberium.h"
#include "astar.h"
#include "overtype.h"

static void PhobosTiberiumChecks()
{
    const auto play = Map.PlayRect;
    const auto random = Scen->RandomNumber;
    const bool growth = Scen->IsTibGrowth;
    const int length = Map.Array.Length();
    constexpr int slot = 10 + 10 * MAP_CELL_H;
    if (length <= slot) Map.Array.Resize(slot + 1);
    auto *saved = length > slot ? Map.Array[slot] : nullptr;
    CellClass cell;
    cell.CellID = Cell(10, 10);
    Map.Array[slot] = &cell;
    Map.PlayRect = Rect(0, 0, 10, 10);
    const int capacity = Map_Cell_Count();
    const int index = Map_Cell_Index(cell.CellID);
    TiberiumClass ore("F03ORE");
    OverlayTypeClass overlay("F03OVERLAY");
    overlay.IsTiberium = true;
    ore.Overlay = &overlay;
    ore.Variety = 1;
    cell.Overlay = overlay.HeapID;
    cell.OverlayData = 0;
    // The extra nodes act as canaries, keeping the regression deterministic
    // even when testing the pre-fix monotonic requeue beyond the arena limit.
    ore.GrowthNodes = new CellNode[capacity + 50]();
    ore.GrowthState = new bool[capacity]();
    ore.GrowthQueue = new PriorityQueueClass<CellNode>(capacity);
    ore.Queue_Growth(cell.CellID);
    const auto queuedRandom = Scen->RandomNumber;
    ore.Queue_Growth(cell.CellID);
    const int next = Scen->RandomNumber();
    Scen->RandomNumber = queuedRandom;
    Check(ore.GrowthQueue->Count() == 1 && ore.GrowthCount == 1 &&
        Scen->RandomNumber() == next,
        "F03 duplicate growth registration consumes no slot or random draw");
    ore.Queue_Growth(Cell(-1, -1));
    ore.Queue_Growth(Cell(511, 511));
    Check(ore.GrowthQueue->Count() == 1, "F03 invalid map and queue-state indices are rejected");
    ore.GrowthCount = capacity - 1;
    ore.GrowthNodes[capacity].Score = 12345;
    Scen->IsTibGrowth = false;
    auto expectedRandom = Scen->RandomNumber;
    const int attempts = abs(expectedRandom()) % 5 + 1;
    float expectedScore = 0;
    for (int i = 0; i < attempts; ++i)
        expectedScore = float(Frame + abs(expectedRandom() % 50));
    const int expectedNext = expectedRandom();
    ore.Growth_AI();
    auto afterRandom = Scen->RandomNumber;
    Check(afterRandom() == expectedNext && ore.GrowthNodes[0].Score == expectedScore,
        "F03 normal growth retry preserves the exact random draws and priority");
    Check(ore.GrowthCount == capacity - 1 && ore.GrowthQueue->Count() == 1 &&
        ore.GrowthState[index] && ore.GrowthNodes[capacity].Score == 12345,
        "F03 growth requeue reuses its node at the arena boundary");
    cell.Overlay = OVERLAY_NONE;
    ore.Growth_AI();
    Check(!ore.GrowthQueue->Count() && !ore.GrowthState[index],
        "F03 depleted resource retires its pending growth state");
    ore.GrowthQueue->Clear();
    ore.GrowthCount = 0;
    ore.GrowthNodes[0].Element = cell.CellID;
    ore.GrowthNodes[0].Score = 0;
    ore.GrowthState[index] = true;
    ore.GrowthQueue->Insert(ore.GrowthNodes[0]);
    Map.Array[slot] = nullptr;
    ore.Growth_AI();
    Check(!ore.GrowthQueue->Count() && !ore.GrowthState[index],
        "F03 removed map cells retire their pending state without using InvalidCell");
    Map.Array[slot] = &cell;
    ore.GrowthNodes[0].Element = Cell(-1, -1);
    ore.GrowthNodes[0].Score = 0;
    ore.GrowthQueue->Insert(ore.GrowthNodes[0]);
    ore.Growth_AI();
    Check(!ore.GrowthQueue->Count(), "F03 invalid extracted nodes make forward progress");
    ore.Clear_Growth();
    ore.Clear_Growth();
    ore.Clear_Spread();
    TiberiumClass::Clear_Spread_State(cell.CellID);
    Check(!ore.GrowthNodes && !ore.GrowthState && !ore.GrowthQueue && !ore.GrowthCount,
        "F03 repeated cleanup and absent spread storage are safe");
    Map.Array[slot] = saved;
    if (length <= slot) Map.Array.Resize(length);
    Map.PlayRect = play;
    Scen->RandomNumber = random;
    Scen->IsTibGrowth = growth;
}
