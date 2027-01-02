// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <bitset>

class FactoryClass;
namespace ProductionIndex {
bool TrackCard(const FactoryClass*, int tab);
void ForgetCards(const FactoryClass*);
}
namespace SidebarState {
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
};
}
