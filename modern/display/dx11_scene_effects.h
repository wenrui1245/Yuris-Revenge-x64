// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "dx11_sprite_raster.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace YR::Display {

constexpr bool Is_Scene_Effect(SceneRasterMode mode)
{
    return mode == SceneRasterMode::Wave || mode == SceneRasterMode::Ripple;
}

// Command-relative origin survives publication at a different screen offset.
// The byte stream owns both the coefficients and the selected sine samples.
struct WaveParameters {
    int originX, originY, dx, dy;
    int add[3], scale[3];
    int strength; // -1 uses the radial wave. Lasers use their current energy.
};
static_assert(sizeof(WaveParameters) == 44);
constexpr unsigned WaveRadii = 423; // floor(sqrt(299^2 + 299^2)) + 1

inline WaveParameters Wave_Data(const SpriteRasterCommand& cmd, std::span<const unsigned> words)
{
    WaveParameters p;
    std::memcpy(&p, words.data() + cmd.shadeOffset / 4, sizeof(p));
    return p;
}

inline bool Valid_Scene_Effect(const SpriteRasterInput& scene, const SpriteRasterCommand& cmd)
{
    if (cmd.depthWrite || cmd.voxelSlot != SpriteRasterCommand::NoVoxel ||
        cmd.firstRow >= scene.rows.size() || cmd.shadeOffset % 4 ||
        cmd.shadeOffset > scene.bytes.size_bytes()) return false;
    const auto available = scene.bytes.size_bytes() - cmd.shadeOffset;
    if (cmd.mode == SceneRasterMode::Ripple) {
        const auto& area = scene.rows[cmd.firstRow];
        const unsigned w = cmd.paletteOffset & 65535, h = cmd.paletteOffset >> 16;
        const unsigned x = cmd.tint & 65535, y = cmd.tint >> 16;
        return w && w <= 256 && h && h <= 128 && w * h <= available && unsigned(cmd.baseZ) <= 65535 &&
            area.firstColumn < unsigned(cmd.width) && area.pixelCount == unsigned(cmd.width) - area.firstColumn &&
            area.leadSkip > 0 && area.leadSkip <= cmd.height &&
            x >= 257 - w && x + area.pixelCount <= 256 + w &&
            y >= 129 - h && y + area.leadSkip <= 128 + h;
    }
    if (available < sizeof(WaveParameters) || cmd.tint > 3 ||
        unsigned(cmd.height) > scene.rows.size() - cmd.firstRow) return false;
    const auto p = Wave_Data(cmd, scene.bytes);
    if (p.dx < -1 || p.dx > 1 || p.dy < -1 || p.dy > 1 ||
        p.originX < -32768 || p.originX > 32768 || p.originY < -32768 || p.originY > 32768 ||
        unsigned(cmd.baseZ) > 65535 || cmd.paletteOffset > 1) return false;
    return cmd.tint == 1 || cmd.tint == 2 ? p.strength >= 0 && p.strength <= 255
        : p.strength == -1 && available >= sizeof(p) + WaveRadii * sizeof(short);
}

// fastmath::sqrtf indexes its mantissa table with 13 bits. Removing the low
// ten bits before flooring the root gives the same integer for all 300x300 radii.
inline int Wave_Radius(unsigned squared)
{
    return int(std::sqrt(std::bit_cast<float>(std::bit_cast<unsigned>(float(squared)) & ~1023u)));
}

inline unsigned short Wave_Color(unsigned pixel, const WaveParameters& p, int strength)
{
    const auto channel = [&](int i, unsigned shift, int bits) {
        const int input = ((pixel >> shift) << bits) & 255;
        const auto sum = 256LL * p.add[i] + static_cast<long long>(input) * p.scale[i];
        return int(std::clamp(input + ((sum * strength) >> 16), 0LL, 255LL)) >> bits;
    };
    return static_cast<unsigned short>((channel(0, 11, 3) << 11) | (channel(1, 5, 2) << 5) | channel(2, 0, 3));
}

// Point_To_Spiral_Index(0,n) = 4*n*n - n + 1. Only n=1..5 survive
// the original signed-byte >0 test. The byte pitch was added to a short*.
constexpr int Ripple_Rows(unsigned index)
{
    return index == 4 ? 2 : index == 15 ? 4 : index == 34 ? 6 : index == 61 ? 8 : index == 96 ? 10 : 0;
}

// Only for a CPU surface borrower or a rejected GPU submission. The legacy
// scan walks toward the sample, so each nonzero offset reads a future pixel.
template<class Depth>
void Replay_Scene_Effect(const SpriteRasterCommand& cmd, std::span<const SpriteRasterRow> rows,
    std::span<const unsigned> words, unsigned short* pixels, int pitch, Depth depth,
    unsigned short* copy = nullptr, int copyPitch = 0)
{
    if (cmd.mode == SceneRasterMode::Ripple) {
        const auto& area = rows[cmd.firstRow];
        const auto* mask = reinterpret_cast<const unsigned char*>(words.data()) + cmd.shadeOffset;
        const int stride = cmd.paletteOffset & 65535;
        for (int y = 0; y < area.leadSkip; ++y) {
            const int v = std::abs(int(cmd.tint >> 16) + y - 128);
            for (int col = 0; col < int(area.pixelCount); ++col) {
                const int u = std::abs(int(cmd.tint & 65535) + col - 256);
                const int delta = Ripple_Rows(mask[v * stride + u]);
                if (!delta || y + delta >= cmd.height ||
                    depth(col, y) <= static_cast<unsigned short>(cmd.baseZ - y)) continue;
                const int x = int(area.firstColumn) + col;
                pixels[y * pitch + x] = pixels[(y + delta) * pitch + x];
                if (copy) copy[y * copyPitch + x] = pixels[y * pitch + x];
            }
        }
        return;
    }
    const auto p = Wave_Data(cmd, words);
    const auto* sine = reinterpret_cast<const unsigned char*>(words.data()) + cmd.shadeOffset + sizeof(p);
    const bool reverse = p.dy < 0 || (!p.dy && p.dx < 0);
    for (int i = 0; i < cmd.height; ++i) {
        const int y = reverse ? cmd.height - 1 - i : i;
        const auto& row = rows[cmd.firstRow + y];
        if (row.firstColumn >= unsigned(cmd.width) || row.pixelCount > unsigned(cmd.width) - row.firstColumn) continue;
        for (unsigned j = 0; j < row.pixelCount; ++j) {
            const int x = int(row.firstColumn + (reverse ? row.pixelCount - 1 - j : j));
            if (depth(x, y) <= static_cast<unsigned short>(cmd.baseZ - y)) continue;
            int strength = p.strength;
            int distance = 0;
            if (strength < 0) {
                const int u = x - p.originX, v = y - p.originY;
                if (std::abs(u) >= 300 || std::abs(v) >= 300) continue;
                short sample;
                std::memcpy(&sample, sine + 2 * Wave_Radius(u * u + v * v), sizeof(sample));
                const int amplitude = (std::min)(std::abs(int(sample)), cmd.tint == 3 ? 9 : 12);
                strength = 110 + amplitude * 8;
                distance = (amplitude >= 2) + (amplitude >= 7) + (amplitude >= 10);
            }
            int sx = x + p.dx * distance, sy = y + p.dy * distance;
            if (cmd.paletteOffset && sx >= cmd.width) { sx -= cmd.width; ++sy; }
            if (cmd.paletteOffset && sx < 0) { sx += cmd.width; --sy; }
            sx = std::clamp(sx, 0, cmd.width - 1);
            sy = std::clamp(sy, 0, cmd.height - 1);
            const auto color = Wave_Color(pixels[sy * pitch + sx], p, strength);
            pixels[y * pitch + x] = color;
            if (copy) copy[y * copyPitch + x] = color;
        }
    }
}

} // namespace YR::Display
