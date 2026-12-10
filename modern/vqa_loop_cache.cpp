// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "vqa_loop_cache.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "vqalib/vqaplayp.h"

namespace {

bool Valid_Frame(const VQAHandleP& vqa, long frame)
{
    return vqa.Foff && frame >= 0 && frame < vqa.NumFrames;
}

long Frame_Offset(const VQAHandleP& vqa, long frame)
{
    return VQAFRAME_OFFSET(vqa.Foff[frame]);
}

bool Cache_Active(const VQAHandleP& vqa, long frame)
{
    return (vqa.Config.OptionFlags & VQAOPTF_LOOPS) && (vqa.AltBufferFlags & VQAABUFF_ALTLOOP)
        && vqa.LoopCache.Ptr && vqa.LoopCache.Size > 0 && vqa.LoopID >= 0
        && frame >= vqa.LoopStartFrame0 && frame <= vqa.LoopEndFrameMode2;
}

bool Cached_Frame(const VQAHandleP& vqa, long frame)
{
    const auto& cache = vqa.LoopCache;
    // Min and Max describe complete frames already present in the buffer.
    return cache.Bytes > 0 && cache.Bytes <= cache.Size && frame >= cache.Min && frame <= cache.Max;
}

long __cdecl Read_Cached_Frame(VQAHandle* handle, long action, void* buffer, long length)
{
    auto& vqa = *reinterpret_cast<VQAHandleP*>(handle);
    auto& cache = vqa.LoopCache;
    if (!cache.Ptr || cache.Bytes < 0 || cache.Bytes > cache.Size
        || cache.Offset < 0 || cache.Offset > cache.Bytes || !Valid_Frame(vqa, cache.Min)) {
        return 1;
    }

    if (action == VQACMD_READ) {
        if (length < 0 || length > cache.Bytes - cache.Offset || (length != 0 && !buffer)) return 1;
        if (length != 0) std::memcpy(buffer, cache.Ptr + cache.Offset, length);
        cache.Offset += length;
        return 0;
    }

    if (action == VQACMD_SEEK || action == VQACMD_SEEKPEEK) {
        auto next = static_cast<std::int64_t>(length);
        switch (reinterpret_cast<std::intptr_t>(buffer)) {
        case SEEK_SET:
            next -= Frame_Offset(vqa, cache.Min);
            break;
        case SEEK_CUR:
            next += cache.Offset;
            break;
        default:
            return 1;
        }
        if (next < 0 || next > cache.Bytes) return 1;
        cache.Offset = static_cast<int>(next);
        return 0;
    }

    // The cache is a slice of the stream. It cannot report the backing file size.
    return 1;
}

long Seek_Source(VQAHandleP& vqa, long frame)
{
    auto* handle = reinterpret_cast<VQAHandle*>(&vqa);
    if (vqa.Config.StreamHandler(handle, VQACMD_SEEK, nullptr, Frame_Offset(vqa, frame))) {
        return VQAERR_SEEK;
    }
    vqa.LoopCache.Offset = -1;
    return VQAERR_NONE;
}

long Append_Frame(VQAHandleP& vqa, long frame, long offset)
{
    auto& cache = vqa.LoopCache;
    auto* handle = reinterpret_cast<VQAHandle*>(&vqa);
    const auto source = vqa.Config.StreamHandler;
    long end = 0;
    if (frame < vqa.NumFrames - 1) {
        end = Frame_Offset(vqa, frame + 1);
    } else if (source(handle, VQACMD_SIZE, &end, 0)) {
        return VQAERR_NONE;
    }
    if (end <= offset || end - offset > cache.Size - cache.Bytes) return VQAERR_NONE;

    const long length = end - offset;
    if (source(handle, VQACMD_SEEK, nullptr, offset)) return VQAERR_SEEK;
    if (source(handle, VQACMD_READ, cache.Ptr + cache.Bytes, length)) return VQAERR_READ;
    cache.Bytes += length;
    cache.Max = frame;
    return VQAERR_NONE;
}

} // namespace

void VqaStreams::Reset_Loop_Cache(VQAHandleP& vqa)
{
    auto& cache = vqa.LoopCache;
    cache.ID = -1;
    cache.Min = -1;
    cache.Max = -1;
    cache.Bytes = 0;
    // Invalidation leaves a stale backing cursor to be restored on the next file read.
    if (!cache.Ptr) cache.Offset = -1;
}

long VqaStreams::Prepare_Frame_Stream(VQAHandleP& vqa)
{
    const auto frame = vqa.Loader.CurFrameNum;
    auto& cache = vqa.LoopCache;
    auto& stream = vqa.Config.StreamHandler;
    if (!Valid_Frame(vqa, frame) || frame > vqa.StopFrame || stream == Read_Cached_Frame) return VQAERR_NONE;
    if ((vqa.Config.OptionFlags & VQAOPTF_LOOPS) && (vqa.LoopIterations > 0 || vqa.LoopIterations == -1)
        && frame > vqa.LoopEndFrameMode2) {
        // The frame loader will seek to the loop start before reading any bytes.
        return VQAERR_NONE;
    }

    // A nonnegative offset also records that the backing stream may need a seek.
    const bool wasCached = cache.Ptr && cache.Offset >= 0;
    if (vqa.Flags & VQADATF_LSLEEP) {
        // Audio can suspend a frame after it has already read the next chunk header.
        if (wasCached && Cached_Frame(vqa, frame)) stream = Read_Cached_Frame;
        return VQAERR_NONE;
    }

    if (Cache_Active(vqa, frame)) {
        if (frame == vqa.LoopStartFrame0 && (cache.ID != vqa.LoopID || cache.Min != frame)) {
            if (cache.Min != frame) {
                cache.Min = frame;
                cache.Max = frame - 1;
                cache.Bytes = 0;
            }
            cache.ID = vqa.LoopID;
        }
        if (cache.ID == vqa.LoopID && cache.Min == vqa.LoopStartFrame0 && Valid_Frame(vqa, cache.Min)) {
            const long offset = Frame_Offset(vqa, frame);
            const long relative = offset - Frame_Offset(vqa, cache.Min);
            if (frame - 1 == cache.Max && relative == cache.Bytes && cache.Bytes >= 0 && cache.Bytes < cache.Size) {
                const long result = Append_Frame(vqa, frame, offset);
                if (result != VQAERR_NONE) return result;
            }
            if (Cached_Frame(vqa, frame) && relative >= 0 && relative < cache.Bytes) {
                cache.Offset = relative;
                stream = Read_Cached_Frame;
                return VQAERR_NONE;
            }
        }
    }

    // After a cached read, the backing cursor need not be at the next frame.
    return wasCached ? Seek_Source(vqa, frame) : VQAERR_NONE;
}

long VqaStreams::Seek_Loop_Frame(VQAHandleP& vqa, long frame)
{
    if (!Valid_Frame(vqa, frame)) return VQAERR_SEEK;
    if (Cache_Active(vqa, frame) && vqa.LoopCache.Min == vqa.LoopStartFrame0 && Cached_Frame(vqa, frame)) {
        return VQAERR_NONE;
    }
    return Seek_Source(vqa, frame);
}
