// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "vqa_buffer_callbacks.h"
#include "vqa_full_frame.h"

#include <cstdlib>

#include "_vqa.h"
#include "vqalib/vqaplayp.h"

std::intptr_t __cdecl VQA_Memory_Handler(VQAHandle*, long action, void* buffer, long nbytes)
{
    switch (action) {
    case VQAMEM_ALLOC:
        return nbytes < 0 ? 0 : reinterpret_cast<std::intptr_t>(std::malloc(nbytes));
    case VQAMEM_FREE:
        std::free(buffer);
        break;
    case VQAMEM_LOCK:
    case VQAMEM_UNLOCK:
        return reinterpret_cast<std::intptr_t>(buffer);
    case VQAMEM_QUERYSIZE:
        *static_cast<long*>(buffer) = -1;
        break;
    }
    return 0;
}

void VQA_UnVQFrame(VQAHandleP* vqa, VQAFrameNode* frame)
{
    auto& drawer = vqa->Drawer;
    if (!frame->Codebook || (drawer.Flags & VQADRWF_STEP) || (vqa->HicolorTableRowStep && !HicolorTable)) return;

    auto* handle = reinterpret_cast<VQAHandle*>(vqa);
    const auto notify = vqa->Config.EventHandler;
    auto* image = notify ? reinterpret_cast<unsigned char*>(notify(handle, VQAEVENT_LOCK, nullptr, 0)) : nullptr;
    if (!image) image = drawer.ImageBuf;
    if (!image) return;

    auto& book = *frame->Codebook;
    auto* indices = (frame->Flags & VQAFRMF_ALTPTR) ? static_cast<unsigned char*>(vqa->AltPtrBuffer) : frame->Pointers;
    auto* codebook = (book.Flags & VQACBF_ALTPTR) ? static_cast<unsigned char*>(vqa->AltCBBuffer) : book.Buffer;
    if (notify && (book.Flags & VQACBF_CBFULL)) {
        book.Flags &= ~VQACBF_CBFULL;
        notify(handle, VQAEVENT_CODEBOOK, codebook, book.CodebookSize);
    }

    const bool deltaFrame = (frame->Flags & VQAFRMF_RSDCOMP) != 0;
    const auto decode = deltaFrame ? vqa->UnVQ2 : vqa->UnVQ1;
    if (decode) {
        decode(codebook, indices, image + drawer.ScreenOffset, drawer.BlocksPerRow, drawer.NumRows, drawer.ImageWidth);
    } else if (!deltaFrame) {
        VqaVideo::Draw_Builtin_Full_Frame(*vqa, *frame, image, codebook, indices);
    }
    if (notify) notify(handle, VQAEVENT_UNLOCK, nullptr, 0);
}
