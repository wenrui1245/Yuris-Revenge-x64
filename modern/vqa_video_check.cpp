// SPDX-License-Identifier: GPL-3.0-or-later
#include "vqa_full_frame.h"

#include <array>
#include <iostream>
#include <stdexcept>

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
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
