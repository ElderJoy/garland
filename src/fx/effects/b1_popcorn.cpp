// Popcorn — WLED v0.14.4 FX.cpp mode_popcorn (MIT; from WS2812FX custom/Popcorn.h), fixed-point instead of float.
#include "fx/fx.h"

using namespace m8;

namespace {
struct Kernel { int32_t pos, vel; uint8_t col; };   // pos, vel: Q16.16 LEDs and LEDs/step
constexpr uint8_t kMaxKernels = 21;                 // WLED ESP8266 limit
}  // namespace

// Intensity = number of kernels, 1..21.
void fxPopcorn(Fx& fx) {
    Kernel* k = fx.alloc<Kernel>(kMaxKernels);
    if (!k) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    if (fx.call == 0)
        for (uint8_t i = 0; i < kMaxKernels; ++i) k[i].pos = -1;

    // WLED at speed 128: gravity (0.0001 + 128/200000) * n LEDs/step², in Q16.16
    const int32_t gravity = int32_t((uint32_t(fx.n) * 97u) >> 1);
    uint8_t count = uint8_t(uint16_t(fx.intensity) * kMaxKernels / 255);
    if (count == 0) count = 1;

    for (uint16_t s = fx.steps(24); s; --s)             // WLED frame time
        for (uint8_t i = 0; i < count; ++i) {
            if (k[i].pos >= 0) {
                k[i].pos += k[i].vel;
                k[i].vel -= gravity;
            } else if (fx.rng->u8() < 2) {              // pop
                const uint32_t peak = ((128u + fx.rnd(128)) * uint32_t(fx.n - 1)) >> 8;
                k[i].pos = 655;                          // 0.01 LED
                k[i].vel = int32_t(uint32_t(sqrt16(2u * uint32_t(gravity) * peak)) << 8);   // v = √(2gh)
                k[i].col = fx.rng->u8();
            }
        }

    m8::fill(fx.px, fx.n, Rgb());
    for (uint8_t i = 0; i < count; ++i) {
        if (k[i].pos < 0) continue;
        const uint32_t idx = uint32_t(k[i].pos) >> 16;
        if (idx < fx.n) fx.px[idx] = fx.color(k[i].col);
    }
}
