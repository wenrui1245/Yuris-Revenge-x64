// SPDX-License-Identifier: GPL-3.0-or-later
R"(
static const uint DepthGlowLineMode = 0x302u;
static const uint DepthShadedLineMode = 0x303u;

int3 ExpandLine565(uint pixel) {
    return int3((pixel >> 8) & 248u, (pixel >> 3) & 252u, (pixel << 3) & 248u);
}

uint PackLine565(int3 rgb) {
    return uint(((rgb.r >> 3) << 11) | ((rgb.g >> 2) << 5) | (rgb.b >> 3)) & 65535u;
}

// First strict Bresenham step at this coordinate. Delta zero spans every step.
uint FirstLineStep(uint level, uint delta, uint d, uint bias) {
    if (!level) return 0u;
    if (!delta || level > delta) return d;
    return (level * d - bias + delta - 1u) / delta;
}

void DrawDepthLine(Command c, uint row, uint firstX, uint end, uint scanline) {
    const Row slope = rows[c.firstRow];
    const uint first = c.shadeOffset & 65535u, past = c.shadeOffset >> 16;
    const uint d = uint(slope.leadSkip), bias = (d - 1u) >> 1u;
    const uint dx = slope.firstColumn, dy = slope.pixelCount;
    const uint x0 = (first * dx + bias) / d;
    const bool up = c.paletteOffset != 0u;
    const uint y = (first * dy + bias) / d + (up ? uint(c.height) - 1u - row : row);
    const uint left = x0 + max(uint(c.x), firstX) - uint(c.x);
    const uint right = x0 + end - uint(c.x);
    const uint begin = max(first, max(FirstLineStep(left, dx, d, bias), FirstLineStep(y, dy, d, bias)));
    const uint limit = min(past, min(FirstLineStep(right, dx, d, bias), FirstLineStep(y + 1u, dy, d, bias)));
    // The thread owning this span processes repeated Z-major hits in order.
    for (uint i = begin; i < limit; ++i) {
        const uint offset = scanline + uint(c.x) + (i * dx + bias) / d - x0;
        const uint packed = colorDepth[offset];
        const uint dz = (i * uint(abs(slope.baseZ)) + bias) / d;
        const uint z = (uint(c.baseZ) + (up ? y : -y) + (slope.baseZ < 0 ? -dz : dz)) & 65535u;
        if (z >= (packed >> 16)) continue;
        uint color;
        if (c.mode == DepthGlowLineMode) {
            const int3 rgb = ExpandLine565(packed);
            color = PackLine565(min(255, rgb + ((asint(c.tint) * rgb) >> 8)));
        } else {
            const int v = int(SceneAlpha(offset));
            if (!v) continue;
            color = v == 127 ? c.tint : PackLine565((ExpandLine565(c.tint) * v) >> 7);
        }
        colorDepth[offset] = (c.depthWrite ? z << 16 : packed & 0xffff0000u) | color;
    }
}
)"
