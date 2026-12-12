// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "rect.h"

#include <span>

class ABuffer;
class SHPStruct;

namespace Raster {

enum class ShroudAsset { Shroud, Fog };
enum class ShroudOp { Replace, Darken, Copy, Light, TileLight };

struct ShroudStamp {
    Rect area; // Clipped destination relative to the tactical top, before ring mapping.
    Point2D source;
    int stride;
    std::span<const unsigned char> pixels; // Raw rows. One immutable image per asset/frame per batch.
    ShroudAsset asset;
    int frame;
    ShroudOp op;
    Point2D tile{0, 0}; // First visible pixel within the 60x30 diamond, for TileLight.
};

class ShroudMaskTarget {
public:
    virtual void Stamp(const ShroudStamp& stamp) noexcept = 0;
    virtual void Clear_Rect(const Rect& area) noexcept = 0;

protected:
    ~ShroudMaskTarget() = default;
};

ShroudMaskTarget* Active_Shroud_Mask(const ABuffer& alpha) noexcept;

// Install only while the target owns tactical alpha. The caller must handle other alpha
// writers and route all readers to the target, or rebuild on the CPU if submission fails.
class ShroudMaskScope {
public:
    ShroudMaskScope(ABuffer& alpha, ShroudMaskTarget& target) noexcept;
    ~ShroudMaskScope();
    ShroudMaskScope(const ShroudMaskScope&) = delete;
    ShroudMaskScope& operator=(const ShroudMaskScope&) = delete;

private:
    friend ShroudMaskTarget* Active_Shroud_Mask(const ABuffer& alpha) noexcept;
    ABuffer& alpha;
    ShroudMaskTarget& target;
    const ShroudMaskScope* previous;
};

void DrawShroudFrame(ABuffer& alpha, const SHPStruct& shape, int frameIndex,
    const Point2D& origin, const Rect& clip, int tacticalTop, ShroudAsset asset = ShroudAsset::Shroud);
void DrawFogFrame(ABuffer& alpha, const SHPStruct& shape, int frameIndex,
    const Point2D& origin, const Rect& clip, int tacticalTop);
void ClearShroudRect(ABuffer& alpha, const Rect& area);

}
