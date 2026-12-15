#pragma once
#include <Arduino.h>

// The one album-art buffer: ART_SIZE x ART_SIZE RGB565 in native byte order,
// ready for LVGL. Allocated once at boot so it never has to find 45 KB of
// contiguous RAM later. The net task writes it only while the UI isn't showing
// it (see fetch_art in net.cpp). Returns nullptr if it couldn't be allocated.
uint16_t* art_buffer();

// Decodes a JPEG read from `in` into art_buffer(), without buffering the file.
// Also returns the dominant colour as 0xRRGGBB, tuned as a dark background tint.
bool art_decode_stream(Stream& in, uint32_t* dominant_rgb);
