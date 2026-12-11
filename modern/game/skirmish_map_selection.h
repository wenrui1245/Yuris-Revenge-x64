// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace SkirmishMapSelection {

template<class Mode>
struct Selection {
    Mode* mode;
    int index;
};

// Keep the saved map if it can actually be loaded. Otherwise follow the game
// mode's existing fallback and look for other usable maps in catalog order.
template<class Mode, class Catalog, class Apply>
Selection<Mode> Select(Mode* requested, Mode* defaultMode, int savedIndex,
                       const Catalog& maps, Apply apply)
{
    const int count = maps.Count();
    if (count == 0) return {nullptr, -1};

    const auto tryMap = [&](Mode* mode, int index) {
        return index >= 0 && index < count && maps[index]
            && mode->IsMapAllowed(maps[index]) && apply(mode, index);
    };
    const auto firstUsable = [&](Mode* mode) {
        if (!mode) return -1;
        if (tryMap(mode, savedIndex)) return savedIndex;
        const int first = mode->FirstValidMapIndex();
        if (first != savedIndex && tryMap(mode, first)) return first;
        // The cooperative mode picks a specific campaign map in its override.
        if (mode->vt_entry_04()) return -1;
        for (int i = 0; i < count; ++i) {
            if (i != savedIndex && i != first && tryMap(mode, i)) return i;
        }
        return -1;
    };

    if (const int index = firstUsable(requested); index >= 0) return {requested, index};
    if (defaultMode != requested) {
        if (const int index = firstUsable(defaultMode); index >= 0) return {defaultMode, index};
    }
    return {nullptr, -1};
}

} // namespace SkirmishMapSelection
