// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors

#include "game/ares_layer.h"

static void LayerChecks()
{
    struct Item {
        int key;
        mutable int reads = 0;
        int Sort_Y() const { ++reads; return key; }
    };
    Item a{INT_MAX}, b{0}, c{0}, d{INT_MIN}, e{0};
    Item* items[] = { &a, &b, &c, &d, nullptr };
    AresLayer::Reorder<Item>(nullptr, 0);
    AresLayer::Reorder(items, 1);
    Check(a.reads == 0, "empty and singleton layers skip coordinate reads");
    AresLayer::Reorder(items, 4);
    Check(items[0] == &b && items[1] == &c && items[2] == &d && items[3] == &a &&
          a.reads == 1 && b.reads == 1 && c.reads == 1 && d.reads == 1,
          "single layer pass preserves vanilla order and reads each key once");
    d.key = INT_MAX;
    a.key = INT_MIN;
    AresLayer::Insert(items, 4, &e);
    Check(items[0] == &b && items[1] == &c && items[2] == &e &&
          items[3] == &d && items[4] == &a && e.reads == 1 && a.reads == 1,
          "insert skips ties and stops at first greater key despite later inversions");
    AresLayer::Reorder(items, 5);
    Check(items[0] == &b && items[1] == &c && items[2] == &e &&
          items[3] == &a && items[4] == &d && a.reads == 2,
          "following layer pass sees movement and preserves ties without caching across frames");
    AresLayer::Insert(items, 0, &a);
    AresLayer::Insert(items, 1, &d);
    AresLayer::Insert(items, 2, &b);
    Check(items[0] == &a && items[1] == &b && items[2] == &d,
          "empty, tail and middle layer insertions preserve pointer identity");
}
