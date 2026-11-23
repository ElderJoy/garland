// Candle (multi) — WLED v0.14.4 FX.cpp candle(true) (MIT): every LED walks its brightness toward random targets.
#include "fx/fx.h"

using namespace m8;

namespace {
struct Flame { uint8_t s, target, step; };
}  // namespace

static void candleStep(Fx& fx, Flame* fl) {
    const uint8_t range = fx.intensity, rnd = uint8_t(range >> 1);
    const uint8_t speedFactor = 2;                       // WLED "regular candle"; the speed slider scales the clock
    for (uint16_t i = 0; i < fx.n; ++i) {
        Flame& f = fl[i];
        if (f.step == 0) { f.s = 128; f.target = uint8_t(130 + fx.rnd(4)); f.step = 1; }
        bool newTarget;
        if (f.target > f.s) { f.s = qadd8(f.s, f.step); newTarget = f.s >= f.target; }
        else                { f.s = qsub8(f.s, f.step); newTarget = f.s <= f.target; }
        if (newTarget) {
            uint8_t t = uint8_t(fx.rnd(rnd) + fx.rnd(rnd));
            if (t < (rnd >> 1)) t = uint8_t((rnd >> 1) + fx.rnd(rnd));
            t = uint8_t(t + (255 - range));
            f.target = t;
            const uint8_t dif = t > f.s ? uint8_t(t - f.s) : uint8_t(f.s - t);
            f.step = uint8_t(dif >> speedFactor);
            if (f.step == 0) f.step = 1;
        }
    }
}

// Intensity = flicker depth (255: from dark to full; 0: steady).
void fxCandle(Fx& fx) {
    Flame* fl = fx.alloc<Flame>(fx.n);
    if (!fl) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    for (uint16_t k = fx.steps(25); k; --k) candleStep(fx, fl);
    for (uint16_t i = 0; i < fx.n; ++i)
        fx.px[i] = fx.color(uint8_t(uint32_t(i) * 255u / fx.n)).scaled(fl[i].s);
}
