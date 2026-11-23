// Ripple — WLED v0.14.4 FX.cpp ripple_base (MIT): drops spawn two wavefronts that run outward and fade.
#include "fx/fx.h"

using namespace m8;

namespace {
struct Drop { uint8_t state; uint8_t color; uint16_t pos; };
}  // namespace

static void blendAt(Fx& fx, int32_t v, Rgb c, uint8_t mag) {
    if (v >= 0 && v < int32_t(fx.n)) fx.px[v] = fx.px[v].lerp(c, mag);
}

// Intensity = drop rate.
void fxRipple(Fx& fx) {
    uint16_t maxDrops = uint16_t(1 + (fx.n >> 2));
    if (maxDrops > 56) maxDrops = 56;                    // WLED ESP8266 limit
    Drop* d = fx.alloc<Drop>(maxDrops);
    if (!d) { m8::fill(fx.px, fx.n, fx.color(0)); return; }

    const uint8_t speed = 128;                           // WLED at speed 128; the speed slider scales the clock
    const uint8_t decay = uint8_t((speed >> 4) + 1);
    m8::fill(fx.px, fx.n, Rgb());
    for (uint16_t i = 0; i < maxDrops; ++i) {
        const uint8_t st = d[i].state;
        if (!st) continue;
        const Rgb c = fx.color(d[i].color);
        const int32_t steps = int32_t(st / decay) - 1;
        const uint32_t prop = uint32_t(steps > 0 ? steps : 0) * (speed + 1u);
        const int32_t propI = int32_t(prop >> 8);
        const uint8_t propF = uint8_t(prop & 0xFF);
        const uint8_t amp = st < 17 ? triwave8(uint8_t((st - 1) * 8)) : uint8_t(255 - (uint32_t(st - 17) * 253u) / 238u);
        const int32_t left = int32_t(d[i].pos) - propI - 1;
        for (int32_t v = left; v < left + 4; ++v) {
            const uint8_t mag = scale8(cubicwave8(uint8_t((propF >> 2) + (v - left) * 64)), amp);
            blendAt(fx, v, c, mag);
            blendAt(fx, left + propI * 2 + 3 - (v - left), c, mag);
        }
    }
    for (uint16_t k = fx.steps(24); k; --k)              // WLED frame time
        for (uint16_t i = 0; i < maxDrops; ++i) {
            if (d[i].state) {
                const uint16_t st = uint16_t(d[i].state + decay);
                d[i].state = st > 254 ? 0 : uint8_t(st);
            } else if (fx.rnd(5100 + 10000) <= fx.intensity) {
                d[i].state = 1;
                d[i].pos = uint16_t(fx.rnd(fx.n));
                d[i].color = fx.rng->u8();
            }
        }
}
