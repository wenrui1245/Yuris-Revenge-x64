// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

struct _VQAHandleP;
struct _VQAFrameNode;

namespace VqaVideo {

// Read a compressed IFF payload at the end of its source buffer and return its offset.
long Read_LCW_Block(_VQAHandleP& vqa, unsigned char* buffer, long capacity, unsigned long size);
long Load_Vectors(_VQAHandleP& vqa, unsigned long size, bool compressed);
long Decode_Palette(_VQAHandleP& vqa, _VQAFrameNode& frame);
long Prepare_Frame(_VQAHandleP& vqa);

} // namespace VqaVideo
