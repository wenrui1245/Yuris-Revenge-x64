// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>

struct _VQAHandleP;
struct _VQAFrameNode;

namespace VqaVideo {

enum class FullFrameFormat { Indexed4x2, Indexed4x4, Indexed4x4Half, RGB5554x4 };

// The low and high bytes of the block indices are stored in separate planes.
bool Decode_Full_Frame(FullFrameFormat format, std::span<const unsigned char> codebook,
    std::span<const unsigned char> indices, std::span<unsigned char> pixels,
    std::size_t blocksPerRow, std::size_t blockRows, std::size_t pitchBytes);
bool Decode_Hicolor_Table_Frame(std::span<const unsigned short> colors, bool alternateRows,
    std::span<const unsigned char> codebook, std::span<const unsigned char> indices,
    std::span<unsigned char> pixels, std::size_t blocksPerRow, std::size_t blockRows, std::size_t pitchBytes);
bool Select_Hicolor_Table_Decoder(_VQAHandleP& vqa, int colorMode, bool alternateRows);
bool Draw_Builtin_Full_Frame(const _VQAHandleP& vqa, const _VQAFrameNode& frame,
    unsigned char* image, const unsigned char* codebook, const unsigned char* indices);

} // namespace VqaVideo
