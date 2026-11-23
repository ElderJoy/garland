// Fairy Twinkle — WLED v0.14.4 FX.cpp mode_fairytwinkle (MIT): mostly-lit fairy lights with short random dark blinks.
#include "fx/fx.h"

using namespace m8;

namespace {
struct Flasher {
    uint16_t start;   // state start, low 16 bits of fx.now
    uint8_t dur;      // state duration, x100 ms
    uint8_t on;
};
}  // namespace

// Intensity = blink rate: higher → shorter lit periods, more frequent blinks.
void fxFairyTwinkle(Fx& fx) {
    Flasher* fl = fx.alloc<Flasher>(fx.n);
    if (!fl) { m8::fill(fx.px, fx.n, fx.color(0)); return; }

    const uint16_t now16 = uint16_t(fx.now);
    const uint16_t riseFall = 400 + 127 * 3;             // WLED at speed 128; the speed slider scales fx.now
    const uint8_t ix = fx.intensity, inv = uint8_t(255 - ix);
    const uint8_t maxDur = uint8_t(riseFall / 100 + (inv >> 2) + 13 + (inv >> 1));
    uint16_t prng = 5100;

    for (uint16_t f = 0; f < fx.n; ++f) {
        Flasher& s = fl[f];
        uint16_t t = uint16_t(now16 - s.start);
        if (t > uint16_t(s.dur) * 100u) {
            s.on = !s.on;
            const bool init = !s.dur;
            if (s.on) s.dur = uint8_t(riseFall / 100 + (inv >> 2) + fx.rnd(12u + (inv >> 1)) + 1);
            else      s.dur = uint8_t(riseFall / 100 + fx.rnd(3u + (127 >> 6)) + 1);
            s.start = now16;
            t = 0;
            if (init) {                                  // start lit
                s.start = uint16_t(s.start - riseFall);
                s.dur = uint8_t(riseFall / 100 + fx.rnd(12u + (inv >> 1)) + 5);
                t = riseFall;
            }
        }
        if (s.on && s.dur > maxDur) s.dur = maxDur;     // react quickly to an intensity change
        if (t > riseFall) t = riseFall;
        const uint8_t prog = uint8_t(255 - (uint32_t(t) * 255u) / riseFall);
        const uint8_t g = scale8(prog, prog);            // WLED gamma8(), approximated by a square
        const uint8_t bri = s.on ? uint8_t(255 - g) : g;

        const uint16_t last = prng;                      // neighbouring LEDs differ enough in colour
        uint16_t diff = 0;
        while (diff < 0x4000) {
            prng = uint16_t(prng * 2053u + 1384u);
            diff = prng > last ? uint16_t(prng - last) : uint16_t(last - prng);
        }
        fx.px[f] = fx.color(uint8_t(prng >> 8)).scaled(bri);
    }
}
