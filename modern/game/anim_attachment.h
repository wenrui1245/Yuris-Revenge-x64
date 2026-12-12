// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

#include <algorithm>
#include <unordered_map>
#include <vector>

// Derived state only. Never retain an iterator across Fire_Out or
// AnimPointerExpired: either callback can detach the same animation.
template<class Owner, class Anim>
class AnimAttachmentIndex {
    struct Group {
        Anim* first;
        std::vector<Anim*> more;
    };
    std::unordered_map<Owner*, Group> groups;
    bool loading = false;

public:
    void BeginLoad() {
        // Swizzle requests can refer to objects not loaded yet. Defer the
        // rebuild to the existing post-load animation pass.
        if (!loading) {
            groups.clear();
            loading = true;
        }
    }

    void Clear() {
        groups.clear();
        loading = false;
    }

    void Add(Anim* anim) {
        if (loading || !anim->OwnerObject || anim->Fetch_ID() == -2) return;
        auto [it, inserted] = groups.try_emplace(anim->OwnerObject, Group{anim, {}});
        if (!inserted) it->second.more.push_back(anim);
    }

    void Remove(Anim* anim) {
        if (loading || !anim->OwnerObject) return;
        const auto it = groups.find(anim->OwnerObject);
        if (it == groups.end()) return;
        auto& group = it->second;
        if (group.first == anim) {
            if (group.more.empty()) {
                groups.erase(it);
                return;
            }
            group.first = group.more.back();
        } else {
            auto pos = std::find(group.more.begin(), group.more.end(), anim);
            if (pos == group.more.end()) return;
            *pos = group.more.back();
        }
        group.more.pop_back();
    }

    template<class List>
    bool HasOther(Anim* anim, const List& all) const {
        if (loading) {
            for (int i = 0; i < all.Count(); ++i)
                if (all[i] != anim && all[i]->OwnerObject == anim->OwnerObject) return true;
            return false;
        }
        const auto it = groups.find(anim->OwnerObject);
        return it != groups.end() && (it->second.first != anim || !it->second.more.empty());
    }

    template<class List>
    void Shorten(Owner* owner, const List& all) const {
        if (loading) {
            for (int i = 0; i < all.Count(); ++i)
                if (all[i]->OwnerObject == owner) all[i]->RemainingIterations = 0;
            return;
        }
        const auto it = groups.find(owner);
        if (it == groups.end()) return;
        it->second.first->RemainingIterations = 0;
        for (Anim* anim : it->second.more) anim->RemainingIterations = 0;
    }
};
