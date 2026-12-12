// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
// Include at file scope, after the game headers, before the fixture's anonymous namespace.
#include "astar.h"

namespace YR::Tests {
struct AStarCapacity {
    static void Run(void (*check)(bool, const char *))
    {
        AStarClass search;
        CellClass cell;
        cell.CellID = Cell(1, 1);
        cell.Height = 0;
        cell.IsUnderBridge = false;
        CellClass *slot = &cell;
        search.CurrentCellHeight = 0;
        // Clear only resets lazily stamped state. There is no allocated map in this fixture.
        search.UniqueID = 1;
        auto *first = search.Create_Node(nullptr, &slot, cell.CellID, 0.0f);
        bool accepted = first != nullptr;
        auto *parent = first;
        for (int n = 1; accepted && n < AStarClass::RegularCapacity; ++n) {
            auto *node = search.Create_Node(parent, &slot, cell.CellID, 1.0f);
            accepted = node && node->Node->Parent == parent->Node && node->PathLength == n + 1;
            parent = node;
        }
        check(accepted && search.RegularOpenNodes->ActiveCount == 131072,
            "Phobos F02 real node allocation passes 65536 and fills 131072 stable nodes");
        check(first == &search.RegularOpenNodes->Nodes[0] && first->Node == &search.RegularNodes->Nodes[0] &&
            parent && parent->Node->Parent == &search.RegularNodes->Nodes[131070],
            "Phobos F02 issued pointers and parent links survive the expanded pool");
        check(!search.Create_Node(parent, &slot, cell.CellID, 1.0f) &&
            search.RegularNodes->ActiveCount == 131072 && search.RegularOpenNodes->ActiveCount == 131072,
            "Phobos F02 full pools reject before either counter or a parent is overwritten");
        bool queued = true;
        for (int n = 0; queued && n < AStarClass::RegularCapacity; ++n)
            queued = search.RegularQueue->Insert(search.RegularOpenNodes->Nodes[n]);
        check(queued && search.RegularQueue->Count() == 131072,
            "Phobos F02 queue accepts every slot of the expanded node pool");
        float previous = -1;
        bool ordered = true;
        while (auto *node = search.RegularQueue->Extract_Min()) {
            ordered &= node->Score >= previous;
            previous = node->Score;
        }
        check(ordered, "Phobos F02 expanded frontier preserves priority order");
        FacingType unchanged = FACING_N;
        check(!search.Build_Final_Path(parent, &unchanged) && unchanged == FACING_N,
            "Phobos F02 a path longer than the output buffer fails before writing");
        search.Clear();
        check(search.RegularNodes->ActiveCount == 0 && search.RegularOpenNodes->ActiveCount == 0 &&
            search.RegularQueue->Count() == 0 && search.Create_Node(nullptr, &slot, cell.CellID, 0.0f) == first,
            "Phobos F02 another search reuses the first slot after exhaustion");
        auto *second = search.Create_Node(first, &slot, cell.CellID, 1.0f);
        FacingType moves[2] = {FACING_N, FACING_N};
        auto *path = search.Build_Final_Path(second, moves);
        check(path && path->Length == 2 && path->Cost == 1 && moves[1] == FACING_NONE,
            "Phobos F02 a normal two-node path retains its cost and terminator");
        // Each pool limit is checked independently, including inconsistent failed-search state.
        search.RegularOpenNodes->ActiveCount = 1;
        search.RegularNodes->ActiveCount = AStarClass::RegularCapacity;
        check(!search.Create_Node(first, &slot, cell.CellID, 1.0f) &&
            search.RegularOpenNodes->ActiveCount == 1,
            "Phobos F02 exhausted data pool cannot advance the open pool");
    }
};
}
