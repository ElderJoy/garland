// Fire 2012 — Mark Kriegsman (MIT, FastLED examples/Fire2012WithPalette), via WLED v0.14.4 mode_fire_2012.
#include "fx/fx.h"

using namespace m8;

static void fireStep(Fx& fx, uint8_t* heat) {
    const uint16_t n = fx.n;
    uint16_t ignition = n / 10 > 3 ? uint16_t(n / 10) : 3;   // 10 % of the strip, at least 3 LEDs
    const uint16_t spark = ignition < n ? ignition : n;
    uint32_t coolMax = (uint32_t(20 + 128 / 3) * 16u) / n + 2;  // WLED cooling at speed 128
    if (coolMax > 255) coolMax = 255;
    for (uint16_t i = 0; i < n; ++i) {                   // 1. cool down
        const uint8_t minT = i < ignition ? uint8_t((ignition - i) / 4 + 16) : 0;
        const uint8_t t = qsub8(heat[i], uint8_t(fx.rnd(coolMax)));
        heat[i] = t < minT ? minT : t;
    }
    for (uint16_t k = uint16_t(n - 1); k > 1 && k < n; --k)  // 2. heat drifts up and diffuses
        heat[k] = uint8_t((heat[k - 1] + (heat[k - 2] << 1)) / 3);
    if (fx.rng->u8() <= fx.intensity) {                  // 3. sparks near the bottom
        const uint16_t y = uint16_t(fx.rnd(spark));
        const uint8_t boost = uint8_t((17 + 16) * (ignition - y / 2) / ignition);
        heat[y] = qadd8(heat[y], uint8_t(96 + 2 * boost + fx.rnd(uint32_t(207 + boost) - (96 + 2 * boost))));
    }
}

// Intensity = sparking (chance of a new spark per step).
void fxFire2012(Fx& fx) {
    uint8_t* heat = fx.alloc<uint8_t>(fx.n);
    if (!heat) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    for (uint16_t k = fx.steps(32); k; --k) fireStep(fx, heat);   // WLED steps every 32 ms
    for (uint16_t i = 0; i < fx.n; ++i) {                // 4. heat → palette; dimmed so cold cells are dark on any palette
        const uint8_t h = heat[i];
        fx.px[i] = fx.color(h < 240 ? h : 240).scaled(qadd8(h, h));
    }
}
