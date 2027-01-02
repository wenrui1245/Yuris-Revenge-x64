// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <bitset>

class FactoryClass;
class TechnoTypeClass;
namespace ProductionIndex {
bool TrackCard(const FactoryClass*, int tab);
void ForgetCards(const FactoryClass*);
}
namespace SidebarState {
void QueueChanged(FactoryClass&, const TechnoTypeClass&);
void Unlink(const FactoryClass*, unsigned tabs);
void Restore();

struct Changes {
    static constexpr unsigned Capacity = 1024;
    std::bitset<Capacity> slots;
    int tab = -1, first = 0;
    bool Mark(int page, int origin, int index, int visible) {
        if (tab != -1 && (page != tab || origin != first)) return false;
        if (index < origin || index - origin >= visible) return true;
        if (unsigned(index - origin) >= Capacity) return false;
        first = origin;
        tab = page;
        slots.set(index - origin);
        return true;
    }
    bool Matches(int page, int origin) const { return page == tab && origin == first; }

    // No factory link exists for waiting orders. Look only at displayed
    // slots on queue mutations, avoiding a catalog index rebuilt on sorts.
    template<typename Cards>
    static int FindCard(const Cards& cards, int count, int origin, int visible, int kind, int id) {
        if (origin < 0 || origin >= count || visible <= 0) return -1;
        for (int i = origin; i < count && i - origin < visible && unsigned(i) < cards.size(); ++i)
            if (cards[i].BuildableType == kind && cards[i].BuildableID == id) return i;
        return -1;
    }
};
}
