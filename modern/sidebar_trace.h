// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace SidebarTrace {
// The fatal handler runs on the faulting thread. Never chase game pointers
// from the handler, or attribute another thread's sidebar work to a fault.
struct Entry {
    const char* phase{};
    int tab{-1}, slot{-1}, type{-1}, id{-1};
    int linked{-1}, stage{-1}, queued{-1}, held{-1};
};
inline thread_local Entry current;
struct Scope {
    Entry previous = current;
    explicit Scope(const char* phase, int tab = -1, int slot = -1, int type = -1, int id = -1) {
        current = {phase, tab, slot, type, id};
    }
    ~Scope() { current = previous; }
    Scope(const Scope&) = delete;
};
}
