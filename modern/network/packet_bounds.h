// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstring>

namespace NetworkPacket {
inline bool Buffer(const void *data, int length, size_t capacity)
{
    return data && length >= 0 && static_cast<size_t>(length) <= capacity;
}
inline bool Payload(const void *data, int length, size_t capacity, size_t header)
{
    return capacity >= header && Buffer(data, length, capacity - header);
}
template<class Header>
bool Receive(const void *data, int length, size_t capacity)
{
    if (!Buffer(data, length, capacity) || static_cast<size_t>(length) < sizeof(Header)) return false;
    Header header;
    std::memcpy(&header, data, sizeof(header));
    return header.Code < 3;
}
}
