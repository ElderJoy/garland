// Integer Perlin noise, 1D and 2D. Port of FastLED noise.cpp (MIT, (c) 2013 FastLED,
// https://github.com/FastLED/FastLED/blob/3.6.0/src/noise.cpp) with FASTLED_NOISE_FIXED = 1.
// The field repeats every 65536 (8-bit) / 2^24 (16-bit) units on each axis, so callers may let
// coordinates wrap freely.
#pragma once

#include "platform.h"

namespace m8 {

// 8-bit: one noise cell = 256 units of x / y. Result 0..255 (mostly 16..240).
uint8_t inoise8(uint16_t x);
uint8_t inoise8(uint16_t x, uint16_t y);
int8_t  inoise8_raw(uint16_t x);              // -64..64
int8_t  inoise8_raw(uint16_t x, uint16_t y);

// 16-bit: one noise cell = 65536 units. Result 0..65535.
uint16_t inoise16(uint32_t x);
uint16_t inoise16(uint32_t x, uint32_t y);
int16_t  inoise16_raw(uint32_t x);
int16_t  inoise16_raw(uint32_t x, uint32_t y);

}  // namespace m8
