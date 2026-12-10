// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "vqa_full_frame.h"

#include <cstring>
#include <limits>

#include "_vqa.h"
#include "unvqtblc.h"
#include "vqalib/vqaplayp.h"

namespace {

constexpr std::size_t hicolorEntries = 1 << 15;

template<std::size_t BlockHeight, std::size_t PixelBytes, bool HalfSize = false, bool AlternateRows = false>
bool Draw_Blocks(std::span<const unsigned char> codebook, std::span<const unsigned char> indices,
    std::span<unsigned char> pixels, std::size_t blocksPerRow, std::size_t blockRows, std::size_t pitchBytes,
    std::span<const unsigned short> colors = {})
{
    constexpr std::size_t readStep = HalfSize || AlternateRows ? 2 : 1;
    constexpr std::size_t writeStep = AlternateRows ? 2 : 1;
    constexpr std::size_t codebookRowBytes = 4 * PixelBytes;
    constexpr std::size_t codebookBlockBytes = BlockHeight * codebookRowBytes;
    constexpr std::size_t outputRows = BlockHeight / readStep;
    constexpr std::size_t rowsPerBlock = outputRows * writeStep;
    constexpr std::size_t outputRowBytes = HalfSize ? codebookRowBytes / 2 : codebookRowBytes;

    if (!blocksPerRow || !blockRows) return true;
    if (blocksPerRow > indices.size() / 2 / blockRows
        || blocksPerRow > pitchBytes / outputRowBytes
        || blockRows > std::numeric_limits<std::size_t>::max() / rowsPerBlock) {
        return false;
    }

    const auto frameRows = blockRows * rowsPerBlock - (writeStep - 1);
    const auto frameWidthBytes = blocksPerRow * outputRowBytes;
    if (frameWidthBytes > pixels.size() || frameRows - 1 > (pixels.size() - frameWidthBytes) / pitchBytes) {
        return false;
    }

    const auto blockCount = blocksPerRow * blockRows;
    const auto codebookEntries = codebook.size() / codebookBlockBytes;
    std::size_t index = 0;
    for (std::size_t blockY = 0; blockY < blockRows; ++blockY) {
        auto* rowStart = pixels.data() + blockY * rowsPerBlock * pitchBytes;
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
                    const auto colorIndex = code & 0x7fff;
                    const auto color = colors.empty() ? colorIndex : colors[colorIndex];
                    for (std::size_t x = 0; x < sizeof(line); x += 2) {
                        line[x] = static_cast<unsigned char>(color);
                        line[x + 1] = static_cast<unsigned char>(color >> 8);
                    }
                }
                for (std::size_t y = 0; y < outputRows; ++y) {
                    std::memcpy(destination + y * writeStep * pitchBytes, line, sizeof(line));
                }
                continue;
            }

            if (code >= codebookEntries) return false;
            const auto* block = codebook.data() + code * codebookBlockBytes;
            for (std::size_t y = 0; y < outputRows; ++y) {
                auto* out = destination + y * writeStep * pitchBytes;
                const auto* in = block + y * readStep * codebookRowBytes;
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

bool VqaVideo::Decode_Hicolor_Table_Frame(std::span<const unsigned short> colors, bool alternateRows,
    std::span<const unsigned char> codebook, std::span<const unsigned char> indices,
    std::span<unsigned char> pixels, std::size_t blocksPerRow, std::size_t blockRows, std::size_t pitchBytes)
{
    if (colors.size() < hicolorEntries) return false;
    if (alternateRows) {
        return Draw_Blocks<4, 2, false, true>(codebook, indices, pixels, blocksPerRow, blockRows, pitchBytes, colors);
    }
    return Draw_Blocks<4, 2>(codebook, indices, pixels, blocksPerRow, blockRows, pitchBytes, colors);
}

bool VqaVideo::Select_Hicolor_Table_Decoder(VQAHandleP& vqa, int colorMode, bool alternateRows)
{
    if (!Hicolor_Init_Table(colorMode)) {
        Hicolor_Clear_Table();
        return false;
    }
    vqa.HicolorTableRowStep = alternateRows ? 2 : 1;
    vqa.UnVQ1 = nullptr;
    vqa.UnVQ2 = alternateRows ? UnVQ2_4x2_Table : UnVQ2_4x4_Table;
    return true;
}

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
    const bool tableColor = header.ColorMode == 1 && vqa.HicolorTableRowStep != 0;
    const bool highColor = header.ColorMode == 1 && (tableColor || header.BlockHeight == 4);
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
    const auto codewords = std::span(codebook, static_cast<std::size_t>(codebookSize));
    const auto blockIndices = std::span(indices, static_cast<std::size_t>(frame.PointerSize));
    if (tableColor) {
        return HicolorTable && Decode_Hicolor_Table_Frame({HicolorTable, hicolorEntries}, vqa.HicolorTableRowStep == 2,
            codewords, blockIndices, pixels, drawer.BlocksPerRow, drawer.NumRows, pitch);
    }
    return Decode_Full_Frame(format, codewords, blockIndices, pixels, drawer.BlocksPerRow, drawer.NumRows, pitch);
}
