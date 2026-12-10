// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

struct _VQAHandle;
struct _VQAHandleP;
struct _VQAFrameNode;

std::intptr_t __cdecl VQA_Memory_Handler(_VQAHandle* vqa, long action, void* buffer, long nbytes);
void VQA_UnVQFrame(_VQAHandleP* vqa, _VQAFrameNode* frame);
