// 8/16-bit fixed-point helpers. A subset of FastLED lib8tion (MIT, (c) 2013 FastLED,
// https://github.com/FastLED/FastLED/tree/master/src/lib8tion), rewritten as plain inline C++.
// Time-based helpers take the time explicitly (fx.now), never millis().
#pragma once

#include "platform.h"
#include "fx/color.h"

namespace m8 {

inline uint8_t  scale8(uint8_t i, uint8_t s)    { return uint8_t((uint16_t(i) * (1 + uint16_t(s))) >> 8); }
inline uint8_t  scale8_video(uint8_t i, uint8_t s) { return (i && s) ? uint8_t(((uint16_t(i) * s) >> 8) + 1) : 0; }
inline uint16_t scale16(uint16_t i, uint16_t s) { return uint16_t((uint32_t(i) * (1 + uint32_t(s))) >> 16); }
inline uint8_t  qadd8(uint8_t a, uint8_t b)     { const unsigned t = unsigned(a) + b; return t > 255 ? 255 : uint8_t(t); }
inline uint8_t  qsub8(uint8_t a, uint8_t b)     { return a > b ? uint8_t(a - b) : 0; }
inline uint8_t  avg8(uint8_t a, uint8_t b)      { return uint8_t((unsigned(a) + b) >> 1); }
inline uint8_t  lerp8(uint8_t a, uint8_t b, uint8_t f) { const uint16_t w = uint16_t(f + (f >> 7)); return uint8_t((a * (256 - w) + b * w) >> 8); }
inline uint16_t lerp16(uint16_t a, uint16_t b, uint16_t f) { return uint16_t(a + ((int32_t(b) - a) * int32_t(f) >> 16)); }
// map 0..255 onto lo..hi
inline uint8_t  map8(uint8_t in, uint8_t lo, uint8_t hi) { return lo + scale8(in, hi - lo); }

inline uint8_t sin8(uint8_t theta) {
    static const uint8_t b_m16[] = {0, 49, 49, 41, 90, 27, 117, 10};
    uint8_t offset = theta;
    if (theta & 0x40) offset = 255 - offset;
    offset &= 0x3F;
    uint8_t secoffset = offset & 0x0F;
    if (theta & 0x40) ++secoffset;
    const uint8_t s2 = (offset >> 4) * 2;
    const uint8_t b = b_m16[s2], m16 = b_m16[s2 + 1];
    const uint8_t mx = uint8_t((m16 * secoffset) >> 4);
    int8_t y = int8_t(mx + b);
    if (theta & 0x80) y = int8_t(-y);
    return uint8_t(y + 128);
}
inline uint8_t cos8(uint8_t theta) { return sin8(theta + 64); }

inline int16_t sin16(uint16_t theta) {
    static const uint16_t base[] = {0, 6393, 12539, 18204, 23170, 27245, 30273, 32137};
    static const uint8_t slope[] = {49, 48, 44, 38, 31, 23, 14, 4};
    uint16_t offset = (theta & 0x3FFF) >> 3;
    if (theta & 0x4000) offset = 2047 - offset;
    const uint8_t section = offset / 256;
    const uint16_t mx = uint16_t(slope[section] * (uint8_t(offset) / 2));
    int16_t y = int16_t(mx + base[section]);
    if (theta & 0x8000) y = int16_t(-y);
    return y;
}
inline int16_t cos16(uint16_t theta) { return sin16(theta + 16384); }

inline uint8_t triwave8(uint8_t in) { if (in & 0x80) in = 255 - in; return uint8_t(in << 1); }
inline uint8_t ease8InOutQuad(uint8_t i) {
    uint8_t j = (i & 0x80) ? 255 - i : i;
    uint8_t jj2 = uint8_t(scale8(j, j) << 1);
    return (i & 0x80) ? 255 - jj2 : jj2;
}
inline uint8_t ease8InOutCubic(uint8_t i) {
    const uint8_t ii = scale8(i, i), iii = scale8(ii, i);
    const uint16_t r1 = uint16_t(3 * uint16_t(ii) - 2 * uint16_t(iii));
    return (r1 & 0x100) ? 255 : uint8_t(r1);
}
inline uint8_t quadwave8(uint8_t in)  { return ease8InOutQuad(triwave8(in)); }
inline uint8_t cubicwave8(uint8_t in) { return ease8InOutCubic(triwave8(in)); }

// beats: t is the effect clock in ms; bpm88 is Q8.8 beats per minute
inline uint16_t beat88(uint16_t bpm88, uint32_t t) { return uint16_t((uint64_t(t) * bpm88 * 280) >> 16); }
inline uint16_t beat16(uint16_t bpm, uint32_t t)   { if (bpm < 256) bpm <<= 8; return beat88(bpm, t); }
inline uint8_t  beat8(uint16_t bpm, uint32_t t)    { return uint8_t(beat16(bpm, t) >> 8); }
inline uint16_t beatsin88(uint16_t bpm88, uint16_t lo, uint16_t hi, uint32_t t, uint16_t phase = 0) {
    const uint16_t s = uint16_t(sin16(beat88(bpm88, t) + phase) + 32768);
    return lo + scale16(s, hi - lo);
}
inline uint16_t beatsin16(uint16_t bpm, uint16_t lo, uint16_t hi, uint32_t t, uint16_t phase = 0) {
    const uint16_t s = uint16_t(sin16(beat16(bpm, t) + phase) + 32768);
    return lo + scale16(s, hi - lo);
}
inline uint8_t beatsin8(uint16_t bpm, uint8_t lo, uint8_t hi, uint32_t t, uint8_t phase = 0) {
    return lo + scale8(sin8(beat8(bpm, t) + phase), hi - lo);
}

inline uint16_t sqrt16(uint32_t x) {
    uint32_t res = 0, bit = 1ul << 30;
    while (bit > x) bit >>= 2;
    while (bit) {
        if (x >= res + bit) { x -= res + bit; res = (res >> 1) + bit; }
        else res >>= 1;
        bit >>= 2;
    }
    return uint16_t(res);
}

// ---- frame helpers ----
inline void fill(Rgb* px, uint16_t n, Rgb c) { for (uint16_t i = 0; i < n; ++i) px[i] = c; }
inline void fadeToBlackBy(Rgb* px, uint16_t n, uint8_t amount) {
    const uint8_t k = 255 - amount;
    for (uint16_t i = 0; i < n; ++i) px[i] = px[i].scaled(k);
}
// FastLED blur1d: each pixel gives `amount` of itself to its neighbours
inline void blur1d(Rgb* px, uint16_t n, uint8_t amount) {
    const uint8_t keep = 255 - amount, seep = amount >> 1;
    Rgb carry;
    for (uint16_t i = 0; i < n; ++i) {
        Rgb cur = px[i];
        Rgb part = cur.scaled(seep);
        cur = cur.scaled(keep);
        cur.add(carry);
        if (i) px[i - 1].add(part);
        px[i] = cur;
        carry = part;
    }
}
// HSV (FastLED "rainbow" hue spacing) → RGB, integer only
Rgb hsv(uint8_t h, uint8_t s, uint8_t v);

}  // namespace m8
