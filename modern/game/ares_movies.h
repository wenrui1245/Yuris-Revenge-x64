// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

#include "movieunlock.h"
#include <map>
#include <string>
#include <cstring>

class CCINIClass;

namespace AresMovies {
class Catalog {
    struct Less {
        using is_transparent = void;
        bool operator()(std::string const &a, std::string const &b) const { return _stricmp(a.c_str(), b.c_str()) < 0; }
        bool operator()(std::string const &a, char const *b) const { return _stricmp(a.c_str(), b) < 0; }
        bool operator()(char const *a, std::string const &b) const { return _stricmp(a, b.c_str()) < 0; }
    };
    struct Entry {
        MovieUnlockableInfo Info{};
        std::string Description;
        int Order;
        bool Locked;
    };
    // Dialog item data addresses and both strings remain stable while movies unlock.
    std::map<std::string, Entry, Less> ByName;
    std::map<int, MovieUnlockableInfo const *> Display;
    bool Custom = false;
public:
    Catalog() = default;
    Catalog(Catalog const &) = delete;
    Catalog &operator=(Catalog const &) = delete;
    void Read(CCINIClass const &movies, CCINIClass const &settings);
    bool Unlock(char const *name, CCINIClass &settings);
    bool Active() const { return Custom; }
    auto const &Visible() const { return Display; }
};
}
