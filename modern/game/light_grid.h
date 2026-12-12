// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

#include <algorithm>
#include <vector>

class LightSourceClass;

namespace LocalLighting {

template<class Light>
bool Changed(Light const& source, int intensity, int red, int green, int blue)
{
    return source.Intensity != intensity || source.RedTint != red ||
           source.GreenTint != green || source.BlueTint != blue;
}

// A light's position and radius are fixed from construction until Load.
// Only enabled lights participate. Brightness, tint and detail stay live.
template<class Light>
class Grid {
    using Bucket = std::vector<Light*>;
    static constexpr int Pitch = 16 * 256;
    static constexpr int Side = 512 / 16;
    Bucket buckets[Side][Side];
    Bucket wide;

    static int Block(long long pos)
    {
        // Saturation also handles positions outside the map near its edges.
        return pos <= 0 ? 0 : pos >= Pitch * Side ? Side - 1 : int(pos / Pitch);
    }

    template<class Edit>
    void EditCoverage(Light* light, Edit edit)
    {
        long long radius = light->Visibility;
        // Bound registration cost for unusually large sources. Preserve the
        // original unsigned visibility calculation for negative INI values.
        if (radius < 0 || radius > 2 * Pitch) {
            edit(wide);
            return;
        }
        const int x0 = Block(light->Position.X - radius);
        const int x1 = Block(light->Position.X + radius);
        const int y0 = Block(light->Position.Y - radius);
        const int y1 = Block(light->Position.Y + radius);
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) edit(buckets[y][x]);
        }
    }

public:
    void Add(Light* light)
    {
        EditCoverage(light, [light](Bucket& bucket) { bucket.push_back(light); });
    }

    void Remove(Light* light)
    {
        EditCoverage(light, [light](Bucket& bucket) {
            auto it = std::find(bucket.begin(), bucket.end(), light);
            if (it != bucket.end()) {
                *it = bucket.back();
                bucket.pop_back();
            }
        });
    }

    template<class Visit>
    void ForEach(int x, int y, Visit visit) const
    {
        // Only independent integer contributions are added. Clamping still
        // happens once, after all local and wide lights have been summed.
        for (Light* light : buckets[Block(y)][Block(x)]) visit(light);
        for (Light* light : wide) visit(light);
    }
};

extern Grid<LightSourceClass> Active;

} // namespace LocalLighting
