// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bink_info.h"

#include <cstdint>
#include <limits>
#include <windows.h>

namespace LegacyBink {

constexpr std::uint32_t protocolVersion = 0x42494b01;
constexpr std::uint32_t bgr32 = 3;
constexpr std::uint32_t rgb555 = 9;
constexpr std::uint32_t rgb565 = 10;

enum class Command : std::uint32_t { Open, MapFrame, Wait, Decode, Next, Seek, Pause, Volume, Copy };

struct Request {
    std::uint32_t version = protocolVersion;
    Command command{};
    std::uint32_t a{}, b{}, c{}, d{};
};

struct Reply {
    std::uint32_t version = protocolVersion;
    std::uint32_t ok = 1;
    std::int32_t value{};
    BinkInfo info{};
    char error[192]{};
};

static_assert(sizeof(Request) == 24 && sizeof(Reply) == 232);

inline std::uint32_t Handle_Value(HANDLE handle)
{
    return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(handle));
}

inline HANDLE Decode_Handle(std::uint32_t value)
{
    return reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(value));
}

inline std::uint32_t Frame_Size(const BinkInfo& info)
{
    if (info.Width <= 0 || info.Height <= 0 || !info.Frames || !info.FrameRate || !info.FrameRateDiv) {
        return 0;
    }
    const auto bytes = std::uint64_t{4} * info.Width * info.Height;
    return bytes <= (std::numeric_limits<int>::max)() ? static_cast<std::uint32_t>(bytes) : 0;
}

class OwnedHandle {
public:
    explicit OwnedHandle(HANDLE handle = nullptr) : value(handle) {}
    ~OwnedHandle() { Reset(); }
    OwnedHandle(const OwnedHandle&) = delete;
    OwnedHandle& operator=(const OwnedHandle&) = delete;
    HANDLE Get() const { return value; }
    explicit operator bool() const { return value && value != INVALID_HANDLE_VALUE; }
    void Reset(HANDLE handle = nullptr)
    {
        if (*this) CloseHandle(value);
        value = handle;
    }
private:
    HANDLE value;
};

} // namespace LegacyBink
