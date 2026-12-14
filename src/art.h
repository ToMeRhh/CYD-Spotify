#pragma once
#include <stddef.h>
#include <stdint.h>

// Decodes a JPEG into a newly allocated ART_SIZE x ART_SIZE RGB565 buffer
// (native byte order, ready for LVGL). `src_width` is the image width reported by
// Spotify (0 = unknown). Returns nullptr on failure. Also returns the dominant
// colour as 0xRRGGBB, tuned for use as a dark background tint.
uint16_t* art_decode(const uint8_t* jpg, size_t len, uint32_t* dominant_rgb);
