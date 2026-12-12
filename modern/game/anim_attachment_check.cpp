// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "anim_attachment.h"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
struct Owner {};
struct Anim {
    int id;
    Owner* OwnerObject;
    int RemainingIterations = 9;
    int Fetch_ID() const { return id; }
};
struct Anims {
    std::array<Anim*, 4> items;
    mutable int reads = 0;
    int Count() const { return static_cast<int>(items.size()); }
    Anim* operator[](int i) const { ++reads; return items[i]; }
};
void Require(bool condition, const char* message)
{
    if (!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}
}

int main()
{
    AnimAttachmentIndex<Owner, Anim> index;
    Owner obj, second;
    Anim first{1, &obj}, last{2, &obj}, third{3, &obj}, fourth{4, &second}, flash{-2, &second};
    Anims all{{&first, &last, &third, &fourth}};
    for (auto* anim : all.items) index.Add(anim);
    index.Add(&flash);
    Require(index.HasOther(&first, all), "shared group");
    Require(!index.HasOther(&fourth, all) && index.HasOther(&flash, all), "MoveFlash exclusion");
    index.Shorten(&obj, all);
    Require(!first.RemainingIterations && !last.RemainingIterations && !third.RemainingIterations &&
            fourth.RemainingIterations && flash.RemainingIterations, "shorten owner only");

    // A nested Fire_Out may detach before the outer operation clears the pointer.
    index.Remove(&first);
    index.Remove(&first);
    first.OwnerObject = nullptr;
    Require(index.HasOther(&third, all), "callback removed another animation");
    index.Remove(&last);
    last.OwnerObject = &second;
    index.Add(&last);
    Require(!index.HasOther(&third, all) && index.HasOther(&fourth, all), "reparent");
    index.Shorten(&second, all);
    Require(!fourth.RemainingIterations && flash.RemainingIterations, "flash shortened");
    Require(!all.reads, "runtime global list read");

    index.BeginLoad();
    third.OwnerObject = &second;
    last.OwnerObject = nullptr;
    index.BeginLoad();
    Require(index.HasOther(&third, all) && all.reads > 0, "restore fallback");
    index.Clear();
    for (auto* anim : all.items) index.Add(anim);
    all.reads = 0;
    Require(index.HasOther(&third, all) && !all.reads, "post-load rebuild");
    index.BeginLoad();
    index.Clear();
    Require(!index.HasOther(&third, all) && !all.reads, "failed load retained state");
    third.OwnerObject = &obj;
    index.Add(&third);
    Require(!index.HasOther(&third, all), "address reuse");
    index.Remove(&third);
}
