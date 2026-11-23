// Meteor — WLED v0.14.4 FX.cpp mode_meteor (MIT; Tweaking4All "Meteor Rain" idea): a head with a randomly decaying trail.
#include "fx/fx.h"

using namespace m8;

static Rgb trailColour(const Fx& fx, uint8_t t) { return fx.color(t).scaled(qadd8(t, t)); }

// Intensity = trail length (higher → each LED decays less often).
void fxMeteor(Fx& fx) {
    uint8_t* trail = fx.alloc<uint8_t>(fx.n);
    if (!trail) { m8::fill(fx.px, fx.n, fx.color(0)); return; }

    const uint8_t keep = uint8_t(255 - fx.intensity);
    for (uint16_t k = fx.steps(24); k; --k)              // WLED frame time
        for (uint16_t i = 0; i < fx.n; ++i)
            if (fx.rng->u8() <= keep) trail[i] = scale8(trail[i], uint8_t(162 + fx.rnd(92)));

    const uint16_t size = uint16_t(1 + fx.n / 20);       // 5 % of the strip
    const uint16_t counter = uint16_t(fx.now * ((128 >> 2) + 8));   // WLED at speed 128
    const uint16_t head = uint16_t((uint32_t(counter) * fx.n) >> 16);
    for (uint16_t j = 0; j < size; ++j) {
        uint32_t idx = uint32_t(head) + j;
        if (idx >= fx.n) idx -= fx.n;
        if (idx < fx.n) trail[idx] = 240;
    }
    for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = trailColour(fx, trail[i]);
}
