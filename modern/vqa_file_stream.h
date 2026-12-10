// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "vqalib/vqaplay.h"

namespace VqaStreams {

// The callbacks report success as zero. File::Seek instead returns a byte position.
template<class File>
long Read_Only_Command(File& file, long action, void* buffer, long length)
{
    switch (action) {
    case VQACMD_READ:
        if (length < 0 || (length != 0 && !buffer)) return 1;
        return length != 0 && file.Read(buffer, length) != length;
    case VQACMD_SIZE: {
        const auto size = file.Size();
        if (!buffer || size < 0) return 1;
        const long streamSize = size;
        std::memcpy(buffer, &streamSize, sizeof(streamSize));
        return 0;
    }
    case VQACMD_SEEK:
    case VQACMD_SEEKPEEK: {
        const auto size = file.Size();
        if (size < 0) return 1;
        const auto origin = reinterpret_cast<std::intptr_t>(buffer);
        long base = 0;
        switch (origin) {
        case SEEK_SET:
            break;
        case SEEK_CUR:
            base = file.Seek(0, SEEK_CUR);
            if (base < 0) return 1;
            break;
        case SEEK_END:
            base = size;
            break;
        default:
            return 1;
        }

        const auto target = static_cast<std::int64_t>(base) + length;
        if (target < 0 || target > size) return 1;
        const auto position = static_cast<long>(target);
        if (action == VQACMD_SEEK) return file.Seek(position, SEEK_SET) != position;

        // A forward peek consumes the last skipped byte. A zero or backward
        // peek checks the byte at the destination and leaves it unread.
        const auto probe = length > 0 ? position - 1 : position;
        if (probe < 0 || probe >= size || file.Seek(probe, SEEK_SET) != probe) return 1;
        unsigned char byte;
        const auto read = file.Read(&byte, 1);
        if (length <= 0 && file.Seek(position, SEEK_SET) != position) return 1;
        return read != 1;
    }
    default:
        return 1;
    }
}

struct Memory_Stream {
    const unsigned char* data;
    long size;
    unsigned long& position;

    long Size() const { return size; }

    long Seek(long offset, int origin)
    {
        if (origin == SEEK_SET) position = offset;
        return position;
    }

    long Read(void* buffer, long length)
    {
        if (position > static_cast<unsigned long>(size) || length > size - static_cast<long>(position)) return 0;
        std::memcpy(buffer, data + position, length);
        position += length;
        return length;
    }
};

} // namespace VqaStreams
