// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "vqa_full_frame.h"

#include <cstring>
#include <limits>

#include "vqalib/vqaplayp.h"

namespace {

template<std::size_t BlockHeight, std::size_t PixelBytes, bool HalfSize = false>
bool Draw_Blocks(std::span<const unsigned char> codebook, std::span<const unsigned char> indices,
    std::span<unsigned char> pixels, std::size_t blocksPerRow, std::size_t blockRows, std::size_t pitchBytes)
{
    constexpr std::size_t step = HalfSize ? 2 : 1;
    constexpr std::size_t codebookRowBytes = 4 * PixelBytes;
    constexpr std::size_t codebookBlockBytes = BlockHeight * codebookRowBytes;
    constexpr std::size_t outputRows = BlockHeight / step;
    constexpr std::size_t outputRowBytes = codebookRowBytes / step;

    if (!blocksPerRow || !blockRows) return true;
    if (blocksPerRow > indices.size() / 2 / blockRows
        || blocksPerRow > pitchBytes / outputRowBytes
        || blockRows > std::numeric_limits<std::size_t>::max() / outputRows) {
        return false;
    }

    const auto frameRows = blockRows * outputRows;
    const auto frameWidthBytes = blocksPerRow * outputRowBytes;
    if (frameWidthBytes > pixels.size() || frameRows - 1 > (pixels.size() - frameWidthBytes) / pitchBytes) {
        return false;
    }

    const auto blockCount = blocksPerRow * blockRows;
    const auto codebookEntries = codebook.size() / codebookBlockBytes;
    std::size_t index = 0;
    for (std::size_t blockY = 0; blockY < blockRows; ++blockY) {
        auto* rowStart = pixels.data() + blockY * outputRows * pitchBytes;
        for (std::size_t blockX = 0; blockX < blocksPerRow; ++blockX, ++index) {
            const unsigned int low = indices[index];
            const unsigned int high = indices[blockCount + index];
            const auto code = (high << 8) | low;
            auto* destination = rowStart + blockX * outputRowBytes;
            const bool solid = PixelBytes == 1 ? high == 0xff : (high & 0x80) != 0;

            if (solid) {
                unsigned char line[outputRowBytes];
                if constexpr (PixelBytes == 1) {
                    std::memset(line, low, sizeof(line));
                } else {
                    for (std::size_t x = 0; x < sizeof(line); x += 2) {
                        line[x] = static_cast<unsigned char>(low);
                        line[x + 1] = static_cast<unsigned char>(high & 0x7f);
                    }
                }
                for (std::size_t y = 0; y < outputRows; ++y) {
                    std::memcpy(destination + y * pitchBytes, line, sizeof(line));
                }
                continue;
            }

            if (code >= codebookEntries) return false;
            const auto* block = codebook.data() + code * codebookBlockBytes;
            for (std::size_t y = 0; y < outputRows; ++y) {
                auto* out = destination + y * pitchBytes;
                const auto* in = block + y * step * codebookRowBytes;
                if constexpr (HalfSize) {
                    out[0] = in[0];
                    out[1] = in[2];
                } else {
                    std::memcpy(out, in, outputRowBytes);
                }
            }
        }
    }
    return true;
}

} // namespace

bool VqaVideo::Decode_Full_Frame(FullFrameFormat format, std::span<const unsigned char> codebook,
    std::span<const unsigned char> indices, std::span<unsigned char> pixels,
    std::size_t blocksPerRow, std::size_t blockRows, std::size_t pitchBytes)
{
    switch (format) {
    case FullFrameFormat::Indexed4x2:
        return Draw_Blocks<2, 1>(codebook, indices, pixels, blocksPerRow, blockRows, pitchBytes);
    case FullFrameFormat::Indexed4x4:
        return Draw_Blocks<4, 1>(codebook, indices, pixels, blocksPerRow, blockRows, pitchBytes);
    case FullFrameFormat::Indexed4x4Half:
        return Draw_Blocks<4, 1, true>(codebook, indices, pixels, blocksPerRow, blockRows, pitchBytes);
    case FullFrameFormat::RGB5554x4:
        return Draw_Blocks<4, 2>(codebook, indices, pixels, blocksPerRow, blockRows, pitchBytes);
    }
    return false;
}

bool VqaVideo::Draw_Builtin_Full_Frame(const VQAHandleP& vqa, const VQAFrameNode& frame,
    unsigned char* image, const unsigned char* codebook, const unsigned char* indices)
{
    const auto& header = vqa.Header;
    const auto& drawer = vqa.Drawer;
    const bool highColor = header.ColorMode == 1 && header.BlockHeight == 4;
    const bool indexed = header.ColorMode == 0 && (header.BlockHeight == 2 || header.BlockHeight == 4);
    if (header.BlockWidth != 4 || (!highColor && !indexed) || !frame.Codebook || !image || !indices) {
        return false;
    }

    const bool halfSize = indexed && header.BlockHeight == 4 && !(header.Flags & VQAHDF_TRANS)
        && (vqa.Config.DrawFlags & VQACFGF_HALFSIZE);
    FullFrameFormat format = FullFrameFormat::Indexed4x4;
    if (highColor) {
        format = FullFrameFormat::RGB5554x4;
    } else if (header.BlockHeight == 2) {
        format = FullFrameFormat::Indexed4x2;
    } else if (halfSize) {
        format = FullFrameFormat::Indexed4x4Half;
    }

    if (drawer.X1 < 0 || drawer.X1 >= drawer.ImageWidth || drawer.Y1 < 0 || drawer.Y1 >= drawer.ImageHeight
        || drawer.BlocksPerRow <= 0 || drawer.NumRows <= 0
        || drawer.BlocksPerRow > (drawer.ImageWidth - drawer.X1) / (halfSize ? 2 : 4)) {
        return false;
    }
    const std::size_t pixelBytes = highColor ? 2 : 1;
    const auto pitch = static_cast<std::size_t>(drawer.ImageWidth) * pixelBytes;
    const auto height = static_cast<std::size_t>(drawer.ImageHeight);
    if (height > std::numeric_limits<std::size_t>::max() / pitch) return false;
    const auto origin = static_cast<std::size_t>(drawer.Y1) * pitch + static_cast<std::size_t>(drawer.X1) * pixelBytes;

    const long codebookCapacity = (frame.Codebook->Flags & VQACBF_ALTPTR) ? vqa.CBBufferSize : vqa.Max_CB_Size;
    const long indexCapacity = (frame.Flags & VQAFRMF_ALTPTR) ? vqa.PtrBufferSize : vqa.Max_Ptr_Size;
    const long codebookSize = frame.Codebook->CodebookSize;
    if (codebookSize < 0 || codebookSize > codebookCapacity || (!codebook && codebookSize)
        || frame.PointerSize < 0 || frame.PointerSize > indexCapacity) {
        return false;
    }

    const auto pixels = std::span(image, height * pitch).subspan(origin);
    return Decode_Full_Frame(format, {codebook, static_cast<std::size_t>(codebookSize)},
        {indices, static_cast<std::size_t>(frame.PointerSize)}, pixels, drawer.BlocksPerRow, drawer.NumRows, pitch);
}
