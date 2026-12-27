// =============================================================================
//  png.h — read and write PNG images (the interface's pictures)
// =============================================================================
//
//  Reading handles what paint programs and Blender write: 8-bit gray, gray +
//  alpha, RGB, RGBA and palette images (and 1/2/4/16-bit versions of them),
//  not interlaced. The pixels are inflated with our own small zlib decoder.
//
//  Writing stores palette images (8-bit) or RGBA, with
//  uncompressed deflate blocks: simple, but the files are big.
// =============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <vector>

// In a namespace, because the program around it may have a PNG reader with the same names.
namespace uipng {
// -----------------------------------------------------------------------------
// PngImage: a picture in memory
//
// Four bytes for each pixel (red, green, blue, alpha), row after row from the
// top. The pixel at (x, y) starts at rgba[(y * w + x) * 4].
// -----------------------------------------------------------------------------
struct PngImage {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;  // w * h * 4, top row first
};

// -----------------------------------------------------------------------------
// decodePng: the bytes of a PNG file -> pixels
//
// Returns false if it can't be read, and `error` says why.
// -----------------------------------------------------------------------------
bool decodePng(const uint8_t* data, size_t size, PngImage& out, std::string& error);

// -----------------------------------------------------------------------------
// encodePng: pixels -> the bytes of a PNG file
//
// With 256 or fewer different colors, and every pixel either solid or fully
// see-through, it writes a palette image .Otherwise
// it writes full RGBA.
// -----------------------------------------------------------------------------
std::vector<uint8_t> encodePng(int w, int h, const uint8_t* rgba);

// -----------------------------------------------------------------------------
// inflateZlib: unpacks zlib data (the compression inside PNG files)
//
// Follows the standards RFC 1950 and 1951. It can also be used on its own.
// -----------------------------------------------------------------------------
bool inflateZlib(const uint8_t* data, size_t size, std::vector<uint8_t>& out, std::string& error);
}  // namespace uipng
