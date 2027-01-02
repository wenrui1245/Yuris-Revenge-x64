// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstring>

namespace UnitTrace {
// A unit can disappear inside nested effects. Keep its INI key by value,
// without holding the unit, allocating or chasing pointers on the fault path.
enum Role { AI, Target, Attacker, Carrier, Passenger, Count };
struct Entry {
    int id;
    char name[25]; // AbstractTypeClass::IniName is TStringID<24>.
};
inline thread_local Entry active[Count]{};

struct Scope {
    Role role;
    Entry previous;
    explicit Scope(Role r) noexcept : role(r), previous(active[r]) { active[r] = {}; }
    template<class Object, class Type>
    Scope(Role r, const Object& object, const Type* type) noexcept : Scope(r) {
        Set(object.ID, type);
    }
    void Clear() noexcept { active[role].name[0] = 0; }
    template<class Type>
    void Set(int id, const Type* type) noexcept {
        if (!type) return;
        static_assert(sizeof(type->IniName) == sizeof(Entry::name));
        auto& entry = active[role];
        entry.id = id;
        std::memcpy(entry.name, type->Name(), sizeof(entry.name) - 1);
        entry.name[24] = 0;
    }
    ~Scope() { active[role] = previous; }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};
}
