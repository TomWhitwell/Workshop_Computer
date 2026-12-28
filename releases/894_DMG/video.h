#pragma once

#define USE_PALETTE 6

#include "display9225_reverse_bits.h"

extern      Pixel_t shades[];
alignas(4)  inline Pixel_t pixels_buffer_1[160];
alignas(4)  inline Pixel_t pixels_buffer_2[160];
inline Pixel_t* pixels_buffer = pixels_buffer_1;

inline __attribute__((always_inline))
void swap_framebuffer() { pixels_buffer = (pixels_buffer == pixels_buffer_1) ? pixels_buffer_2 : pixels_buffer_1; }

#if USE_PALETTE == 1
// palette grayscale
alignas(4) inline Pixel_t shades[4] = {
    reverse_bits<16>(0xFFFF), // White
    reverse_bits<16>(0xAD55), // Light gray
    reverse_bits<16>(0x52AA), // Dark gray
    reverse_bits<16>(0x0000)  // Black
};

#elif USE_PALETTE == 2
// palette bright greem
alignas(4) inline Pixel_t shades[4] = {
    reverse_bits<16>(0xDFEA), // White
    reverse_bits<16>(0xAE68), // Light gray
    reverse_bits<16>(0x74E6), // Dark gray
    reverse_bits<16>(0x0000)  // Black
};

#elif USE_PALETTE == 3
// palette lcd-like
alignas(4) inline Pixel_t shades[4] = {
    reverse_bits<16>(0x8F80), // White
    reverse_bits<16>(0x24CC), // Light gray
    reverse_bits<16>(0x4402), // Dark gray
    reverse_bits<16>(0x0A40)  // Black
};

#elif USE_PALETTE == 4
// palette green-yellow
alignas(4) inline Pixel_t shades[4] = {
    reverse_bits<16>(0x84A0), // White
    reverse_bits<16>(0x4B40), // Light gray
    reverse_bits<16>(0x2AA0), // Dark gray
    reverse_bits<16>(0x1200)  // Black
};

#elif USE_PALETTE == 5
// palette dark green
alignas(4) inline Pixel_t shades[4] = {
    reverse_bits<16>(0x9CE7), // White
    reverse_bits<16>(0x4B44), // Light gray
    reverse_bits<16>(0x1941), // Dark gray
    reverse_bits<16>(0x0A21)  // Black
};

#elif USE_PALETTE == 6
// GBC Default DMG Background Palette (RGB565)
alignas(4) inline Pixel_t __scratch_y("shades") shades[4] = {
    reverse_bits<16>(0xFFFF), // White
    reverse_bits<16>(0x7FE6), // Light gray (Lime Green)
    reverse_bits<16>(0x0318), // Dark gray (Medium Blue)
    reverse_bits<16>(0x0000)  // Black
};
#endif