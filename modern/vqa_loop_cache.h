// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

struct _VQAHandleP;

namespace VqaStreams {

void Reset_Loop_Cache(_VQAHandleP& vqa);
long Prepare_Frame_Stream(_VQAHandleP& vqa);
long Seek_Loop_Frame(_VQAHandleP& vqa, long frame);

} // namespace VqaStreams
