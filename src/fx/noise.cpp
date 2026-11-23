// FastLED noise.cpp (MIT), 1D/2D integer paths only; see noise.h.
#include "fx/noise.h"
#include "fx/math8.h"

namespace m8 {
namespace {

const uint8_t kPerm[257] PROGMEM = {
    151, 160, 137,  91,  90,  15, 131,  13, 201,  95,  96,  53, 194, 233,   7, 225,
    140,  36, 103,  30,  69, 142,   8,  99,  37, 240,  21,  10,  23, 190,   6, 148,
    247, 120, 234,  75,   0,  26, 197,  62,  94, 252, 219, 203, 117,  35,  11,  32,
     57, 177,  33,  88, 237, 149,  56,  87, 174,  20, 125, 136, 171, 168,  68, 175,
     74, 165,  71, 134, 139,  48,  27, 166,  77, 146, 158, 231,  83, 111, 229, 122,
     60, 211, 133, 230, 220, 105,  92,  41,  55,  46, 245,  40, 244, 102, 143,  54,
     65,  25,  63, 161,   1, 216,  80,  73, 209,  76, 132, 187, 208,  89,  18, 169,
    200, 196, 135, 130, 116, 188, 159,  86, 164, 100, 109, 198, 173, 186,   3,  64,
     52, 217, 226, 250, 124, 123,   5, 202,  38, 147, 118, 126, 255,  82,  85, 212,
    207, 206,  59, 227,  47,  16,  58,  17, 182, 189,  28,  42, 223, 183, 170, 213,
    119, 248, 152,   2,  44, 154, 163,  70, 221, 153, 101, 155, 167,  43, 172,   9,
    129,  22,  39, 253,  19,  98, 108, 110,  79, 113, 224, 232, 178, 185, 112, 104,
    218, 246,  97, 228, 251,  34, 242, 193, 238, 210, 144,  12, 191, 179, 162, 241,
     81,  51, 145, 235, 249,  14, 239, 107,  49, 192, 214,  31, 181, 199, 106, 157,
    184,  84, 204, 176, 115, 121,  50,  45, 127,   4, 150, 254, 138, 236, 205,  93,
    222, 114,  67,  29,  24,  72, 243, 141, 128, 195,  78,  66, 215,  61, 156, 180,
    151};

inline uint8_t P(unsigned i) { return pgm_read_byte(&kPerm[i]); }   // i ≤ 256

// lib8tion avg7 / avg15: average rounding toward the first argument
inline int8_t  avg7(int8_t i, int8_t j)    { return int8_t((i >> 1) + (j >> 1) + (i & 1)); }
inline int16_t avg15(int16_t i, int16_t j) { return int16_t((i >> 1) + (j >> 1) + (i & 1)); }

inline uint16_t ease16InOutQuad(uint16_t i) {
    uint16_t j = (i & 0x8000) ? uint16_t(65535 - i) : i;
    uint16_t jj2 = uint16_t(scale16(j, j) << 1);
    return (i & 0x8000) ? uint16_t(65535 - jj2) : jj2;
}

inline int16_t lerp15by16(int16_t a, int16_t b, uint16_t frac) {
    if (b > a) return int16_t(a + scale16(uint16_t(b - a), frac));
    return int16_t(a - scale16(uint16_t(a - b), frac));
}
inline int8_t lerp7by8(int8_t a, int8_t b, uint8_t frac) {
    if (b > a) return int8_t(a + scale8(uint8_t(b - a), frac));
    return int8_t(a - scale8(uint8_t(a - b), frac));
}

inline int16_t grad16(uint8_t hash, int16_t x, int16_t y) {
    hash &= 7;
    int16_t u, v;
    if (hash < 4) { u = x; v = y; } else { u = y; v = x; }
    if (hash & 1) u = int16_t(-u);
    if (hash & 2) v = int16_t(-v);
    return avg15(u, v);
}
inline int16_t grad16(uint8_t hash, int16_t x) {
    hash &= 15;
    int16_t u, v;
    if (hash > 8) { u = x; v = x; }
    else if (hash < 4) { u = x; v = 1; }
    else { u = 1; v = x; }
    if (hash & 1) u = int16_t(-u);
    if (hash & 2) v = int16_t(-v);
    return avg15(u, v);
}
inline int8_t grad8(uint8_t hash, int8_t x, int8_t y) {
    int8_t u, v;
    if (hash & 4) { u = y; v = x; } else { u = x; v = y; }
    if (hash & 1) u = int8_t(-u);
    if (hash & 2) v = int8_t(-v);
    return avg7(u, v);
}
inline int8_t grad8(uint8_t hash, int8_t x) {
    int8_t u, v;
    if (hash & 8) { u = x; v = x; }
    else if (hash & 4) { u = 1; v = x; }
    else { u = x; v = 1; }
    if (hash & 1) u = int8_t(-u);
    if (hash & 2) v = int8_t(-v);
    return avg7(u, v);
}

}  // namespace

int16_t inoise16_raw(uint32_t x, uint32_t y) {
    const uint8_t X = uint8_t(x >> 16), Y = uint8_t(y >> 16);
    const uint8_t A = uint8_t(P(X) + Y), AA = P(A), AB = P(A + 1u);
    const uint8_t B = uint8_t(P(X + 1u) + Y), BA = P(B), BB = P(B + 1u);
    uint16_t u = uint16_t(x), v = uint16_t(y);
    const int16_t xx = int16_t((u >> 1) & 0x7FFF), yy = int16_t((v >> 1) & 0x7FFF);
    const int16_t xn = int16_t(xx - 0x8000), yn = int16_t(yy - 0x8000);
    u = ease16InOutQuad(u);
    v = ease16InOutQuad(v);
    const int16_t X1 = lerp15by16(grad16(P(AA), xx, yy), grad16(P(BA), xn, yy), u);
    const int16_t X2 = lerp15by16(grad16(P(AB), xx, yn), grad16(P(BB), xn, yn), u);
    return lerp15by16(X1, X2, v);
}

uint16_t inoise16(uint32_t x, uint32_t y) {
    const uint32_t pan = uint32_t(int32_t(inoise16_raw(x, y)) + 17308L) * 484u;
    return uint16_t(pan >> 8);
}

int16_t inoise16_raw(uint32_t x) {
    const uint8_t X = uint8_t(x >> 16);
    const uint8_t AA = P(P(X)), BA = P(P(X + 1u));
    uint16_t u = uint16_t(x);
    const int16_t xx = int16_t((u >> 1) & 0x7FFF), xn = int16_t(xx - 0x8000);
    u = ease16InOutQuad(u);
    return lerp15by16(grad16(P(AA), xx), grad16(P(BA), xn), u);
}

uint16_t inoise16(uint32_t x) {
    return uint16_t(uint32_t(int32_t(inoise16_raw(x)) + 17308L) << 1);
}

int8_t inoise8_raw(uint16_t x, uint16_t y) {
    const uint8_t X = uint8_t(x >> 8), Y = uint8_t(y >> 8);
    const uint8_t A = uint8_t(P(X) + Y), AA = P(A), AB = P(A + 1u);
    const uint8_t B = uint8_t(P(X + 1u) + Y), BA = P(B), BB = P(B + 1u);
    uint8_t u = uint8_t(x), v = uint8_t(y);
    const int8_t xx = int8_t((u >> 1) & 0x7F), yy = int8_t((v >> 1) & 0x7F);
    const int8_t xn = int8_t(xx - 0x80), yn = int8_t(yy - 0x80);
    u = ease8InOutQuad(u);
    v = ease8InOutQuad(v);
    const int8_t X1 = lerp7by8(grad8(P(AA), xx, yy), grad8(P(BA), xn, yy), u);
    const int8_t X2 = lerp7by8(grad8(P(AB), xx, yn), grad8(P(BB), xn, yn), u);
    return lerp7by8(X1, X2, v);
}

uint8_t inoise8(uint16_t x, uint16_t y) {
    const int n = inoise8_raw(x, y) + 64;          // 0..128
    return qadd8(uint8_t(n), uint8_t(n));
}

int8_t inoise8_raw(uint16_t x) {
    const uint8_t X = uint8_t(x >> 8);
    const uint8_t AA = P(P(X)), BA = P(P(X + 1u));
    uint8_t u = uint8_t(x);
    const int8_t xx = int8_t((u >> 1) & 0x7F), xn = int8_t(xx - 0x80);
    u = ease8InOutQuad(u);
    return lerp7by8(grad8(P(AA), xx), grad8(P(BA), xn), u);
}

uint8_t inoise8(uint16_t x) {
    const int n = inoise8_raw(x) + 64;
    return qadd8(uint8_t(n), uint8_t(n));
}

}  // namespace m8
