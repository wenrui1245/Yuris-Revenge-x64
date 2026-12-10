// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "vqa_lcw.h"
#include "lcw_codec.h"

#include <algorithm>

#include "vqalib/vqaplayp.h"

namespace {

int Decode_Block(const VQAHandleP& vqa, const unsigned char* source, long offset, long size,
    long capacity, unsigned char* destination, long outputSize)
{
    if (!source || !destination || offset < 0 || offset > capacity || size <= 0
        || size > capacity - offset || outputSize <= 0) {
        return -1;
    }
    return LCW::Decode_VQA({source + offset, static_cast<std::size_t>(size)},
        {destination, static_cast<std::size_t>(outputSize)}, vqa.Header.Version < VQAHD_VER3);
}

} // namespace

long VqaVideo::Read_LCW_Block(VQAHandleP& vqa, unsigned char* buffer, long capacity, unsigned long size)
{
    const auto padded = PADSIZE(size);
    if (!buffer || capacity < 0 || !size || padded < size || padded > static_cast<unsigned long>(capacity)) {
        return -1;
    }
    const auto offset = capacity - static_cast<long>(padded);
    auto* handle = reinterpret_cast<VQAHandle*>(&vqa);
    if (vqa.Config.StreamHandler(handle, VQACMD_READ, buffer + offset, padded)) return -1;
    return offset;
}

long VqaVideo::Load_Vectors(VQAHandleP& vqa, unsigned long size, bool compressed)
{
    auto& frame = *vqa.Loader.CurFrame;
    long offset = 0;
    if (compressed) {
        offset = Read_LCW_Block(vqa, frame.Pointers, vqa.Max_Ptr_Size, size);
        if (offset < 0) return VQAERR_READ;
    } else {
        const auto padded = PADSIZE(size);
        if (!frame.Pointers || vqa.Max_Ptr_Size < 0 || padded < size
            || padded > static_cast<unsigned long>(vqa.Max_Ptr_Size)) {
            return VQAERR_READ;
        }
        auto* handle = reinterpret_cast<VQAHandle*>(&vqa);
        if (padded && vqa.Config.StreamHandler(handle, VQACMD_READ, frame.Pointers, padded)) return VQAERR_READ;
    }
    frame.PtrOffset = offset;
    frame.PointerSize = size;
    frame.Flags &= ~(VQAFRMF_PTRCOMP | VQAFRMF_ALTPTR);
    if (compressed) frame.Flags |= VQAFRMF_PTRCOMP;
    return VQAERR_NONE;
}

long VqaVideo::Decode_Palette(VQAHandleP& vqa, VQAFrameNode& frame)
{
    if (!(frame.Flags & VQAFRMF_PALCOMP)) return VQAERR_NONE;
    const auto outputSize = std::min(vqa.Max_Pal_Size, static_cast<long>(sizeof(vqa.Drawer.Palette_24)));
    const int size = Decode_Block(vqa, frame.Palette, frame.PalOffset, frame.PaletteSize,
        vqa.Max_Pal_Size, frame.Palette, outputSize);
    if (size < 0) return VQAERR_READ;
    frame.PaletteSize = size;
    frame.Flags &= ~VQAFRMF_PALCOMP;
    return VQAERR_NONE;
}

long VqaVideo::Prepare_Frame(VQAHandleP& vqa)
{
    if (vqa.Drawer.Flags & VQADRWF_STEP) return VQAERR_NONE;
    auto* frame = vqa.Drawer.CurFrame;
    if (!frame || !frame->Codebook) return VQAERR_READ;

    auto& book = *frame->Codebook;
    if (book.Flags & VQACBF_CBCOMP) {
        const bool alternate = (vqa.AltBufferFlags & VQAABUFF_ALTCB) != 0;
        auto* output = alternate ? static_cast<unsigned char*>(vqa.AltCBBuffer) : book.Buffer;
        const long outputSize = alternate ? vqa.CBBufferSize : std::min<long>(vqa.CBBufferSize, vqa.Max_CB_Size);
        const int size = Decode_Block(vqa, book.Buffer, book.CBOffset, book.CodebookSize, vqa.Max_CB_Size,
            output, outputSize);
        if (size < 0) return VQAERR_READ;
        book.CodebookSize = size;
        book.Flags &= ~(VQACBF_CBCOMP | VQACBF_ALTPTR);
        if (alternate) book.Flags |= VQACBF_ALTPTR;
    }

    const long palette = Decode_Palette(vqa, *frame);
    if (palette != VQAERR_NONE) return palette;

    if (frame->Flags & VQAFRMF_PTRCOMP) {
        const bool alternate = (vqa.AltBufferFlags & VQAABUFF_ALTPTR) != 0;
        auto* output = alternate ? static_cast<unsigned char*>(vqa.AltPtrBuffer) : frame->Pointers;
        const long outputSize = alternate ? vqa.PtrBufferSize : std::min<long>(vqa.PtrBufferSize, vqa.Max_Ptr_Size);
        const int size = Decode_Block(vqa, frame->Pointers, frame->PtrOffset, frame->PointerSize, vqa.Max_Ptr_Size,
            output, outputSize);
        if (size < 0) return VQAERR_READ;
        frame->PointerSize = size;
        frame->Flags &= ~(VQAFRMF_PTRCOMP | VQAFRMF_ALTPTR);
        if (alternate) frame->Flags |= VQAFRMF_ALTPTR;
    }
    return VQAERR_NONE;
}
