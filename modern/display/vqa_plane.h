// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace YR::Display {

// The VQA decoder retains the previous image for skipped blocks. The GPU
// borrows its unscaled rows only while uploading the current frame.
struct VqaPlane {
    enum class Format : unsigned { Indexed = 1, RGB555, RGB565 };
    Format format;
    const unsigned char* pixels;
    int width, height, pitch;
    const unsigned char* palette; // 256 RGB triples, six bits per component
    bool paletteChanged;
    bool transparent = false; // source index zero, independent of the palette colour
};

} // namespace YR::Display
