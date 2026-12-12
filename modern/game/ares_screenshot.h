// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#pragma once

#include "dsurface.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>

namespace AresScreenshot {
#pragma pack(push, 1)
struct Header {
    BITMAPFILEHEADER file;
    BITMAPINFOHEADER info;
    DWORD red, green, blue;
};
#pragma pack(pop)
static_assert(sizeof(Header) == 66);

struct Image {
    Header header{};
    std::unique_ptr<unsigned char[]> pixels;

    bool Prepare(int width, int height, int bytes, DWORD r, DWORD g, DWORD b)
    {
        pixels.reset();
        if (width <= 0 || height <= 0 || (bytes != 2 && bytes != 4) || !r || !g || !b ||
            (r & g) || (r & b) || (g & b) || (bytes == 2 && (r | g | b) > 0xffffu)) return false;
        const uint64_t row = uint64_t(width) * bytes;
        const uint64_t stride = (row + 3) & ~uint64_t(3);
        if (row > INT_MAX || stride > (MAXDWORD - sizeof(Header)) / height) return false;
        const DWORD size = static_cast<DWORD>(stride * height);
        pixels.reset(new (std::nothrow) unsigned char[size]);
        if (!pixels) return false;
        header.file.bfType = 0x4d42;
        header.file.bfOffBits = sizeof(Header);
        header.file.bfSize = sizeof(Header) + size;
        header.info.biSize = sizeof(BITMAPINFOHEADER);
        header.info.biWidth = width;
        header.info.biHeight = -height;
        header.info.biPlanes = 1;
        header.info.biBitCount = WORD(8 * bytes);
        header.info.biCompression = BI_BITFIELDS;
        header.info.biSizeImage = size;
        header.red = r;
        header.green = g;
        header.blue = b;
        return true;
    }

    bool Copy(const void *source, int pitch)
    {
        if (!pixels || !source) return false;
        const auto *src = static_cast<const unsigned char *>(source);
        const int height = -header.info.biHeight;
        const size_t row = size_t(header.info.biWidth) * (header.info.biBitCount / 8);
        const size_t stride = header.info.biSizeImage / height;
        if (size_t(pitch < 0 ? -int64_t(pitch) : pitch) < row) return false;
        if (pitch > 0 && size_t(pitch) == row && row == stride) {
            std::memcpy(pixels.get(), src, header.info.biSizeImage);
        } else {
            // Copy only the visible bytes. An odd-width 16-bit BMP needs two zero pad bytes.
            for (int y = 0; y < height; ++y) {
                auto *dst = pixels.get() + y * stride;
                std::memcpy(dst, src + int64_t(y) * pitch, row);
                if (stride != row) std::memset(dst + row, 0, stride - row);
            }
        }
        return true;
    }

    bool Write(char const *path) const
    {
        if (!pixels) return false;
        HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        const bool ok = WriteFile(file, &header, sizeof(header), &written, nullptr) && written == sizeof(header) &&
            WriteFile(file, pixels.get(), header.info.biSizeImage, &written, nullptr) && written == header.info.biSizeImage;
        if (CloseHandle(file) && ok) return true;
        DeleteFileA(path);
        SetLastError(ERROR_WRITE_FAULT);
        return false;
    }
};

using Name = char[96];
inline void Filename(Name &name, SYSTEMTIME const &t)
{
    sprintf_s(name, "SCRN.%04u%02u%02u-%02u%02u%02u-%05u.BMP",
        t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
}

inline bool Save(Image const &image)
{
    SYSTEMTIME time{};
    GetLocalTime(&time);
    Name name;
    Filename(name, time);
    if (image.Write(name)) return true;
    if (GetLastError() != ERROR_FILE_EXISTS) return false;
    // One bounded retry for simultaneous captures, without probing prior names.
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    Name alternate;
    sprintf_s(alternate, "%.*s-%lu-%lld.BMP", int(std::strlen(name) - 4), name,
        GetCurrentProcessId(), counter.QuadPart);
    return image.Write(alternate);
}

inline bool Capture(HWND window, DSurface &surface, Image &image)
{
    RECT client{};
    if (!window || IsIconic(window) || !GetClientRect(window, &client) ||
        client.right <= 0 || client.bottom <= 0) return false;
    const auto bounds = surface.Get_Rect();
    int x = 0, y = 0, width = bounds.Width, height = bounds.Height;
    // DX11 scales the full memory frame. DirectDraw can back the client
    // with a larger desktop or an off-screen primary, both needing clipping.
    if (WindowedMode && surface.Is_Direct_Draw()) {
        POINT origin{};
        if (!DSurface::Client_To_Surface(window, &origin)) return false;
        x = MAX(0, origin.x);
        y = MAX(0, origin.y);
        width = MIN(width, origin.x + client.right) - x;
        height = MIN(height, origin.y + client.bottom) - y;
    }
    DWORD r = 0xf800, g = 0x07e0, b = 0x001f;
    if (surface.Is_Direct_Draw()) {
        DDPIXELFORMAT format{};
        format.dwSize = sizeof(format);
        auto *dd = surface.Get_DD_Surface();
        if (!dd || dd->GetPixelFormat(&format) != DD_OK || !(format.dwFlags & DDPF_RGB)) return false;
        r = format.dwRBitMask;
        g = format.dwGBitMask;
        b = format.dwBBitMask;
    }
    const int bytes = surface.Bytes_Per_Pixel();
    if (!image.Prepare(width, height, bytes, r, g, b)) return false;
    // A normal read lock resolves deferred sprites. The presentation callback
    // alone would expose the uncomposited base layer.
    const void *src = surface.Lock(Point2D(x, y));
    if (!src) return false;
    const bool copied = bytes == surface.Bytes_Per_Pixel() && image.Copy(src, surface.Stride());
    const Rect unchanged(0, 0, 0, 0);
    return surface.Unlock_Region(&unchanged) && copied;
}
}
