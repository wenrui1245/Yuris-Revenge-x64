// SPDX-License-Identifier: GPL-3.0-or-later
// Native x64 standalone check: cl /std:c++20 /EHsc skirmish_map_selection_check.cpp
#include "skirmish_map_selection.h"

#include <cstdio>
#include <string_view>

namespace {

struct Map {
    const char* filename;
    int modes;
    bool available;
};

struct Catalog {
    Map entries[4]{
        {"first.yrm", 1, true},
        {"missing.yrm", 2, false},
        {"selected.yrm", 2, true},
        {"last.yrm", 2, true},
    };
    int count = 4;

    int Count() const { return count; }
    const Map* operator[](int index) const { return &entries[index]; }
};

struct Mode {
    int mask;
    int first;
    bool cooperative = false;

    bool IsMapAllowed(const Map* map) const { return (map->modes & mask) != 0; }
    int FirstValidMapIndex() const { return first; }
    bool vt_entry_04() const { return cooperative; }
};

bool Check(const Catalog& maps, Mode* requested, Mode* fallback, int saved,
           Mode* expectedMode, int expectedIndex, std::string_view expectedFile)
{
    std::string_view loadedFile = "previous.yrm";
    const auto result = SkirmishMapSelection::Select(requested, fallback, saved, maps,
        [&](Mode*, int index) {
            const Map* map = maps[index];
            if (!map->available) return false;
            loadedFile = map->filename;
            return true;
        });
    if (result.mode == expectedMode && result.index == expectedIndex && loadedFile == expectedFile) return true;
    std::fprintf(stderr, "saved map %d yielded map %d and file %s, expected map %d\n",
        saved, result.index, loadedFile.data(), expectedIndex);
    return false;
}

} // namespace

int main()
{
    static_assert(sizeof(void*) == 8);
    Catalog maps;
    Mode battle{1, 0};
    Mode other{2, 1};
    Mode empty{4, -1};
    Mode coop{2, 1, true};
    if (!Check(maps, &other, &battle, 3, &other, 3, "last.yrm")
        || !Check(maps, &other, &battle, 0, &other, 2, "selected.yrm")
        || !Check(maps, &other, &battle, 1, &other, 2, "selected.yrm")
        || !Check(maps, &other, &battle, 999, &other, 2, "selected.yrm")
        || !Check(maps, &coop, &battle, -1, &battle, 0, "first.yrm")
        || !Check(maps, &empty, &battle, 0, &battle, 0, "first.yrm")
        || !Check(maps, &empty, &empty, -1, nullptr, -1, "previous.yrm")
        || !Check(maps, nullptr, &battle, -1, &battle, 0, "first.yrm")) return 1;

    maps.count = 0;
    if (!Check(maps, &battle, &other, 0, nullptr, -1, "previous.yrm")) return 1;
    std::puts("skirmish map restore, fallback, loader file and empty catalog checks passed");
}
