// SPDX-License-Identifier: GPL-3.0-or-later
#include "vqa_buffer_callbacks.h"
#include "vqa_full_frame.h"

#include <array>
#include <iostream>
#include <stdexcept>
#include <type_traits>
#include <windows.h>

#include "vqalib/vqaplayp.h"

namespace {

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void Check_Format(VqaVideo::FullFrameFormat format, std::size_t sourceRows, std::size_t pixelBytes,
    std::size_t sampleStep)
{
    constexpr std::size_t pitch = 21;
    constexpr unsigned char untouched = 0xce;
    const auto blockBytes = 4 * sourceRows * pixelBytes;
    std::array<unsigned char, 65> codebook{};
    for (std::size_t i = 0; i < codebook.size(); ++i) codebook[i] = static_cast<unsigned char>(i);
    const std::array<unsigned char, 8> indices{1, 0x25, 0, 0xf9, 0, 0xff, 0, 0x83};
    auto blockIndices = indices;
    if (pixelBytes == 1) blockIndices.back() = 0xff;

    std::array<unsigned char, pitch * 8 + 1> pixels;
    pixels.fill(untouched);
    const auto codewords = std::span(codebook).subspan(1, 2 * blockBytes);
    auto image = std::span(pixels).subspan(1);
    Require(VqaVideo::Decode_Full_Frame(format, codewords, blockIndices, image, 2, 2, pitch),
        "decode a full frame with mixed solid and codebook blocks");

    const auto rowsPerBlock = sourceRows / sampleStep;
    const auto bytesPerBlockRow = 4 * pixelBytes / sampleStep;
    for (std::size_t y = 0; y < 8; ++y) {
        for (std::size_t x = 0; x < pitch; ++x) {
            unsigned char expected = untouched;
            if (y < 2 * rowsPerBlock && x < bytesPerBlockRow) {
                const auto codeOffset = y < rowsPerBlock ? blockBytes : 0;
                const auto rowOffset = (y % rowsPerBlock) * sampleStep * 4 * pixelBytes;
                expected = codewords[codeOffset + rowOffset + x * sampleStep];
            } else if (y < 2 * rowsPerBlock && x < bytesPerBlockRow * 2) {
                if (pixelBytes == 2 && x % 2 != 0) {
                    expected = y < rowsPerBlock ? 0x7f : 3;
                } else {
                    expected = y < rowsPerBlock ? 0x25 : 0xf9;
                }
            }
            Require(image[y * pitch + x] == expected, "incorrect pixel or overwritten row padding");
        }
    }
    Require(pixels.front() == untouched, "unaligned destination writes stay within the frame");

    const auto before = pixels;
    Require(!VqaVideo::Decode_Full_Frame(format, codewords, std::span(blockIndices).first(7), image, 2, 2, pitch)
        && !VqaVideo::Decode_Full_Frame(format, codewords, blockIndices, image.first(1), 2, 2, pitch)
        && !VqaVideo::Decode_Full_Frame(format, codewords, blockIndices, image, 2, 2, 1)
        && !VqaVideo::Decode_Full_Frame(format, codewords.first(blockBytes), blockIndices, image, 2, 2, pitch)
        && pixels == before, "reject a truncated index plane, short destination, invalid pitch, or missing codeword");
}

void Check_Draw_Origin()
{
    VQAHandleP vqa{};
    vqa.Header.BlockWidth = 4;
    vqa.Header.BlockHeight = 4;
    vqa.Config.DrawFlags = VQACFGF_HALFSIZE;
    vqa.Drawer.ImageWidth = 9;
    vqa.Drawer.ImageHeight = 7;
    vqa.Drawer.BlocksPerRow = 1;
    vqa.Drawer.NumRows = 1;
    vqa.Drawer.X1 = 3;
    vqa.Drawer.Y1 = 3;
    vqa.CBBufferSize = 16;
    vqa.PtrBufferSize = 2;
    VQACBNode book{};
    book.Flags = VQACBF_ALTPTR;
    book.CodebookSize = 16;
    VQAFrameNode frame{};
    frame.Codebook = &book;
    frame.Flags = VQAFRMF_ALTPTR;

    const std::array<unsigned char, 16> codebook{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    const std::array<unsigned char, 2> indices{};
    std::array<unsigned char, 63> image{};
    Require(VqaVideo::Draw_Builtin_Full_Frame(vqa, frame, image.data(), codebook.data(), indices.data())
        && image[30] == 1 && image[31] == 3 && image[39] == 9 && image[40] == 11
        && image[32] == 0 && image[48] == 0,
        "draw the half-frame at its configured origin using alternate buffers");

    vqa.Header.Flags = VQAHDF_TRANS;
    Require(VqaVideo::Draw_Builtin_Full_Frame(vqa, frame, image.data(), codebook.data(), indices.data())
        && image[31] == 2 && image[48] == 9 && image[60] == 16,
        "full frames in a transparent movie use full resolution as in the legacy drawer");
    const auto before = image;
    vqa.Drawer.X1 = 6;
    Require(!VqaVideo::Draw_Builtin_Full_Frame(vqa, frame, image.data(), codebook.data(), indices.data())
        && image == before, "the image origin cannot wrap blocks into the next row");
    vqa.Drawer.X1 = 3;
    vqa.Drawer.Y1 = 4;
    Require(!VqaVideo::Draw_Builtin_Full_Frame(vqa, frame, image.data(), codebook.data(), indices.data())
        && image == before, "the image origin cannot place pixels below the buffer");
}

struct SurfaceEvents {
    unsigned char* image{};
    unsigned char* codebook{};
    int locks{};
    int unlocks{};
    int codebooks{};
};

SurfaceEvents surfaceEvents;

std::intptr_t __cdecl Test_Surface_Event(VQAHandle*, long action, void* buffer, long nbytes)
{
    switch (action) {
    case VQAEVENT_LOCK:
        ++surfaceEvents.locks;
        return reinterpret_cast<std::intptr_t>(surfaceEvents.image);
    case VQAEVENT_CODEBOOK:
        Require(buffer == surfaceEvents.codebook && nbytes == 16, "the codebook event receives its original buffer");
        ++surfaceEvents.codebooks;
        break;
    case VQAEVENT_UNLOCK:
        ++surfaceEvents.unlocks;
        break;
    }
    return 0;
}

void Check_Buffer_Callbacks()
{
    struct SurfaceMemory {
        void* address{};
        ~SurfaceMemory()
        {
            if (address) VirtualFree(address, 0, MEM_RELEASE);
        }
    } allocation;
#ifdef _WIN64
    // These addresses have a zero low DWORD, which would turn a truncated lock into a null result.
    for (std::uintptr_t high : {2, 3, 4, 5}) {
        allocation.address = VirtualAlloc(reinterpret_cast<void*>(high << 32), 16,
            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (allocation.address) break;
    }
#else
    allocation.address = VirtualAlloc(nullptr, 16, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#endif
    Require(allocation.address != nullptr, "allocate test surface memory");
    auto* pixels = static_cast<unsigned char*>(allocation.address);

    VQAHandleP vqa{};
    static_assert(std::is_same_v<decltype(vqa.Config.StreamHandler), VQA_H_FUNC>);
    static_assert(std::is_same_v<decltype(vqa.Config.AudioHandler), VQA_H_FUNC>);
    vqa.Config.EventHandler = Test_Surface_Event;
    vqa.Config.MemoryHandler = VQA_Memory_Handler;
    const auto memoryHandler = vqa.Config.MemoryHandler;
    const auto address = reinterpret_cast<std::intptr_t>(pixels);
    Require(memoryHandler(nullptr, VQAMEM_LOCK, pixels, 16) == address
        && memoryHandler(nullptr, VQAMEM_UNLOCK, pixels, 16) == address,
        "memory callback returns the full surface address");
    long budget = 0;
    Require(memoryHandler(nullptr, VQAMEM_QUERYSIZE, &budget, 0) == 0 && budget == -1
        && memoryHandler(nullptr, VQAMEM_ALLOC, nullptr, -1) == 0,
        "memory callback preserves its query and failure results");
    auto* block = reinterpret_cast<unsigned char*>(memoryHandler(nullptr, VQAMEM_ALLOC, nullptr, 16));
    Require(block != nullptr, "the default memory callback returns a usable allocation");
    block[15] = 0x9c;
    Require(memoryHandler(nullptr, VQAMEM_FREE, block, 0) == 0, "free via the default memory callback");

    std::array<unsigned char, 16> codebook{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    std::array<unsigned char, 16> fallback{};
    std::array<unsigned char, 2> indices{};
    vqa.Header.BlockWidth = 4;
    vqa.Header.BlockHeight = 4;
    vqa.Drawer.ImageBuf = fallback.data();
    vqa.Drawer.ImageWidth = 4;
    vqa.Drawer.ImageHeight = 4;
    vqa.Drawer.BlocksPerRow = 1;
    vqa.Drawer.NumRows = 1;
    vqa.Max_CB_Size = codebook.size();
    vqa.Max_Ptr_Size = indices.size();
    VQACBNode book{};
    book.Buffer = codebook.data();
    book.CodebookSize = codebook.size();
    book.Flags = VQACBF_CBFULL;
    VQAFrameNode frame{};
    frame.Codebook = &book;
    frame.Pointers = indices.data();

    surfaceEvents = {pixels, codebook.data()};
    VQA_UnVQFrame(&vqa, &frame);
    Require(pixels[0] == 1 && pixels[15] == 16 && fallback.front() == 0
        && surfaceEvents.locks == 1 && surfaceEvents.unlocks == 1 && surfaceEvents.codebooks == 1,
        "frame drawing uses the full lock address, not the fallback surface");
    surfaceEvents.image = nullptr;
    VQA_UnVQFrame(&vqa, &frame);
    Require(fallback == codebook && surfaceEvents.locks == 2 && surfaceEvents.unlocks == 2
        && surfaceEvents.codebooks == 1, "null locks still draw into the configured fallback buffer");
}

} // namespace

int main()
{
    try {
        using VqaVideo::FullFrameFormat;
        Check_Format(FullFrameFormat::Indexed4x2, 2, 1, 1);
        Check_Format(FullFrameFormat::Indexed4x4, 4, 1, 1);
        Check_Format(FullFrameFormat::Indexed4x4Half, 4, 1, 2);
        Check_Format(FullFrameFormat::RGB5554x4, 4, 2, 1);
        Check_Draw_Origin();
        Check_Buffer_Callbacks();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
