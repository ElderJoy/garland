// ESPurna garland animations, ported (code/espurna/garland/animations/anim_*.h):
// Start, Glow, PixieDust, Sparkr, Stars, Spread, RandCyc, Fly, Assemble, RandRun.
//
// Each keeps its per-step integer algorithm; one step = 23 ms x the old per-animation
// cycleFactor (the ESPurna step at 60 LEDs, boot speed 50), run through fx.steps().
// Intensity 128 reproduces the old parameters; other values scale one of them.
#include "fx/fx.h"

namespace {

constexpr uint16_t kStepMs = 23;
const Rgb kWhite(0xFFFFFF);

// ESPurna Anim::glowSetUp / glowForEachLed / glowRun (garland.cpp:646-662)
struct Glow {
    uint8_t phase, freq;
    int8_t spd;
    void setup(Rng& r) {
        int s = r.range(4, 13);
        if (s > 8) s -= 17;
        spd = int8_t(s);
        freq = uint8_t(r.range(20, 60));
        phase = 0;
    }
    // brightness 127..191 for LED i
    uint8_t k(uint16_t i) const {
        const int8_t b = int8_t(uint8_t(phase + uint8_t(i) * freq));
        const int a = b < 0 ? -int(b) : int(b);
        return uint8_t(127 + (a >> 1));
    }
    Rgb apply(Rgb c, uint16_t i) const { return c.scaled(k(i)); }
    void run() { phase = uint8_t(phase + spd); }
};

// v * intensity / 128 (intensity 128 = v)
inline uint32_t byIx(uint32_t v, uint8_t ix) { return v * ix / 128u; }

// an event with rate256/256 expected occurrences per step: whole part + a random remainder
inline uint16_t events(Rng& r, uint32_t rate256) {
    return uint16_t((rate256 >> 8) + (r.u8() < (rate256 & 0xFF) ? 1 : 0));
}

inline Rgb mulDiv(Rgb c, uint32_t num, uint32_t den) {
    return Rgb(uint8_t(c.r * num / den), uint8_t(c.g * num / den), uint8_t(c.b * num / den));
}

inline void fallback(Fx& fx) { m8::fill(fx.px, fx.n, fx.color(0)); }

void shuffle(uint16_t* seq, uint16_t n, Rng& r) {
    for (uint16_t i = n; i > 1; --i) {
        const uint16_t j = uint16_t(r.below(i));
        const uint16_t t = seq[i - 1];
        seq[i - 1] = seq[j];
        seq[j] = t;
    }
}

}  // namespace

// ---------------------------------------------------------------- Start (anim_start.h)
// A white comet sweeps the strip, then it dissolves into colour sparkles that dim to black; then
// it repeats. Intensity: tail length (fade per step 50 at 128). Long strips sweep several LEDs per
// step so 600 LEDs no longer outlast the scene. The sparkles replace the old full-strip white
// noise, which re-rolled every LED every step and read as harsh flicker.
void fxLegacyStart(Fx& fx) {
    struct S { uint32_t phase; };
    S* s = fx.alloc<S>();
    if (!s) { fallback(fx); return; }
    const uint16_t n = fx.n;
    const uint32_t f = fx.intensity ? 50u * 128u / fx.intensity : 255u;
    const uint8_t fade = uint8_t(f > 255 ? 255 : (f < 1 ? 1 : f));
    const uint16_t adv = uint16_t(1 + n / 200);
    for (uint16_t k = fx.steps(kStepMs); k--;) {
        if (s->phase < n) {
            for (uint16_t a = 0; a < adv && s->phase < n; ++a) fx.px[s->phase++] = kWhite;
            for (uint16_t i = 0; i < n; ++i) fx.px[i].fade(fade);
        } else {
            const uint32_t env = 255u - (s->phase - n) / 2u;          // 255 → 0 over the 512 phases
            for (uint16_t i = 0; i < n; ++i) fx.px[i].fade(12);
            for (uint16_t k2 = uint16_t(1 + n / 25); k2--;) {
                const Rgb c = fx.color(fx.rng->u8());
                fx.px[fx.rnd(n)] = c.scaled(uint8_t(env));
            }
            s->phase += 2;
            if (s->phase > uint32_t(n) + 512) s->phase = 0;
        }
    }
}

// ---------------------------------------------------------------- Glow (anim_glow.h)
// The whole strip in one colour, cross-fading to contrast colours, with a glow ripple and
// optional white flashes. Intensity: colour change speed.
// Fixes: dead `inc` removed; one-colour palette never blinks to black (Palette::contrast);
// flashes accumulate, so they appear on short strips too.
void fxLegacyGlow(Fx& fx) {
    struct S { Glow g; Rgb prev, cur; uint16_t interp, spd, dp; uint32_t flashAcc; };
    S* s = fx.alloc<S>();
    if (!s) { fallback(fx); return; }
    Rng& r = *fx.rng;
    const uint16_t n = fx.n;
    if (fx.call == 0) {
        s->prev = fx.pal->rndInterp(r);
        s->cur = fx.pal->rndInterp(r);
        s->interp = 0;
        s->spd = uint16_t(r.range(10, 20));              // per mille per step
        s->dp = r.coin() ? 0 : uint16_t(r.range(5, 20));  // flashes, per mille of LEDs per step
        s->g.setup(r);
    }
    uint32_t spd = byIx(s->spd, fx.intensity);
    if (spd < 1) spd = 1;
    for (uint16_t k = fx.steps(kStepMs); k--;) {
        const Rgb actual = s->prev.lerp(s->cur, uint8_t(uint32_t(s->interp) * 255u / 1000u));
        s->interp = uint16_t(s->interp + spd);
        if (s->interp >= 1000) {
            s->interp = 0;
            s->prev = s->cur;
            s->cur = fx.pal->contrast(s->prev, r);
        }
        for (uint16_t i = 0; i < n; ++i) fx.px[i] = s->g.apply(actual, i);
        s->g.run();
        if (s->dp) {
            s->flashAcc += uint32_t(n) * s->dp;
            while (s->flashAcc >= 1000) {
                s->flashAcc -= 1000;
                fx.px[r.below(n)] = kWhite;
            }
        }
    }
}

// ---------------------------------------------------------------- PixieDust (anim_pixiedust.h)
// A boundary sweeps the strip changing the colour, trailing white dust.
// Intensity: dust width (20 LEDs at 128). Fix: both directions pick contrast colours.
void fxLegacyPixieDust(Fx& fx) {
    struct S { Glow g; Rgb prev, cur; int32_t phase; int8_t inc; };
    S* s = fx.alloc<S>();
    if (!s) { fallback(fx); return; }
    Rng& r = *fx.rng;
    const int32_t n = fx.n;
    int32_t dust = int32_t(byIx(20, fx.intensity));
    if (dust < 2) dust = 2;
    if (fx.call == 0) {
        s->cur = fx.pal->rndInterp(r);
        s->prev = fx.pal->rndInterp(r);
        s->inc = int8_t(r.dir());
        s->phase = s->inc > 0 ? -dust / 2 : n + dust / 2;
        s->g.setup(r);
    }
    for (uint16_t k = fx.steps(kStepMs); k--;) {
        if (s->inc > 0) {
            for (int32_t i = 0; i < n; ++i) fx.px[i] = s->g.apply(i > s->phase ? s->prev : s->cur, uint16_t(i));
            if (++s->phase >= 4 * n) {
                s->phase = -dust / 2;
                s->prev = s->cur;
                s->cur = fx.pal->contrast(s->prev, r);
            }
        } else {
            for (int32_t i = 0; i < n; ++i) fx.px[i] = s->g.apply(i < s->phase ? s->prev : s->cur, uint16_t(i));
            if (--s->phase <= -3 * n) {
                s->phase = n + dust / 2;
                s->prev = s->cur;
                s->cur = fx.pal->contrast(s->prev, r);
            }
        }
        s->g.run();
        for (int32_t q = s->phase - dust / 2; q < s->phase + dust / 2; ++q) {
            if (q < 0 || q >= n) continue;
            const int32_t d = q > s->phase ? q - s->phase : s->phase - q;
            int32_t mix = d * 255 / dust + (int32_t(r.u8()) - 125);
            mix = mix < 0 ? 0 : (mix > 255 ? 255 : mix);
            fx.px[q] = kWhite.lerp(fx.px[q], uint8_t(mix));
        }
    }
}

// ---------------------------------------------------------------- Sparkr (anim_sparkr.h)
// A random-order fill with the next colour (white spark at the fill point), then an idle
// phase with random white sparks. Intensity: idle spark chance (1/3 per step at 128).
// Fixes: uint16 permutation (works above 256 LEDs); glow applied to the drawn LED.
void fxLegacySparkr(Fx& fx) {
    struct S { Glow g; Rgb prev, cur; uint32_t phase; };
    S* s = fx.alloc<S>();
    const uint16_t n = fx.n;
    uint16_t* seq = fx.alloc<uint16_t>(n);
    if (!s || !seq) { fallback(fx); return; }
    Rng& r = *fx.rng;
    if (fx.call == 0) {
        s->g.setup(r);
        s->phase = 0;
        s->cur = fx.pal->rndInterp(r);
        s->prev = fx.pal->rndInterp(r);
        for (uint16_t i = 0; i < n; ++i) seq[i] = i;
        shuffle(seq, n, r);
    }
    const uint32_t chance = byIx(85, fx.intensity);
    for (uint16_t k = fx.steps(kStepMs); k--;) {
        for (uint16_t i = 0; i < n; ++i) {
            const uint16_t pos = seq[i];
            if (i == s->phase) fx.px[pos] = kWhite;
            else fx.px[pos] = s->g.apply(i > s->phase ? s->prev : s->cur, pos);
        }
        s->g.run();
        if (s->phase > n && r.below(256) < chance) fx.px[r.below(n)] = kWhite;
        if (++s->phase > 2u * n) {
            s->phase = 0;
            s->prev = s->cur;
            s->cur = fx.pal->contrast(s->prev, r);
            shuffle(seq, n, r);
        }
    }
}

// ---------------------------------------------------------------- Stars (anim_stars.h)
// Stars light up and fade out at random LEDs. Intensity: density.
// Fixes: uint16 positions (works above 256 LEDs, no double probability at 0..87); the spawn
// rate grows with length above 60 LEDs, so long strips are not sparse.
void fxLegacyStars(Fx& fx) {
    struct S { uint8_t inc; };
    S* s = fx.alloc<S>();
    const uint16_t n = fx.n;
    uint8_t* ph = fx.alloc<uint8_t>(n);
    Rgb* col = fx.alloc<Rgb>(n);
    if (!s || !ph || !col) { fallback(fx); return; }
    Rng& r = *fx.rng;
    if (fx.call == 0) {
        s->inc = uint8_t(r.range(2, 5));   // average interval between new stars, steps
        memset(ph, 255, n);
    }
    const uint32_t len = n > 60 ? n : 60;
    const uint32_t rate = byIx(256u * len / (60u * s->inc), fx.intensity);
    for (uint16_t k = fx.steps(kStepMs); k--;) {
        for (uint16_t i = 0; i < n; ++i) {
            const uint8_t phi = ph[i];
            if (phi < 254) {
                fx.px[i] = col[i].scaled(uint8_t(phi <= 127 ? phi << 1 : (255 - phi) << 1));
                ph[i] = uint8_t(phi + 2);
            } else {
                fx.px[i] = Rgb();
            }
        }
        for (uint16_t e = events(r, rate); e--;) {
            const uint16_t pos = uint16_t(r.below(n));
            if (ph[pos] > 250) {
                ph[pos] = 0;
                col[pos] = fx.pal->rndInterp(r);
            }
        }
    }
}

// ---------------------------------------------------------------- Spread (anim_spread.h)
// Colour drops spread out to +-15 LEDs while fading. Intensity: drop rate.
// Fixes: width capped at 15 (no byte underflow); scratch starts cleared; integer 50 % blend.
void fxLegacySpread(Fx& fx) {
    constexpr int32_t kMinW = 10, kMaxW = 15, kTries = 5;
    struct S { uint8_t fade, inc; };
    S* s = fx.alloc<S>();
    const uint16_t n = fx.n;
    Rgb* col = fx.alloc<Rgb>(n);
    uint8_t* seq = fx.alloc<uint8_t>(n);
    if (!s || !col || !seq) { fallback(fx); return; }
    Rng& r = *fx.rng;
    if (fx.call == 0) {
        s->fade = uint8_t(r.range(1, 20));
        s->inc = uint8_t(r.range(2, 4));
    }
    const uint32_t rate = byIx(256u / s->inc, fx.intensity);
    for (uint16_t k = fx.steps(kStepMs * 2); k--;) {
        m8::fill(fx.px, n, Rgb());
        for (int32_t i = 0; i < n; ++i) {
            if (col[i].isBlack()) { seq[i] = 0; continue; }
            const int32_t width = kMaxW - seq[i];
            const Rgb c = col[i];
            const int32_t lo = i - width < 0 ? 0 : i - width;
            const int32_t hi = i + width >= n ? n - 1 : i + width;
            for (int32_t j = lo; j <= hi; ++j) {
                Rgb& p = fx.px[j];
                if (p.isBlack()) p = c;
                else p = Rgb(m8::avg8(p.r, c.r), m8::avg8(p.g, c.g), m8::avg8(p.b, c.b));
            }
            col[i].fade(s->fade);
            if (seq[i]) --seq[i];
        }
        for (uint16_t e = events(r, rate); e--;) {
            int32_t pos = -1;
            for (int32_t t = 0; t < kTries; ++t) {
                pos = int32_t(r.below(n));
                for (int32_t j = pos - kMaxW; j < pos + kMaxW; ++j)
                    if (j >= 0 && j < n && !col[j].isBlack()) { pos = -1; break; }
                if (pos >= 0) break;
            }
            if (pos < 0) break;
            col[pos] = fx.pal->rndInterp(r);
            seq[pos] = uint8_t(r.range(kMinW, kMaxW));
        }
    }
}

// ---------------------------------------------------------------- RandCyc (anim_randcyc.h)
// Every LED walks the palette at its own random pace. Intensity: walk speed (0..3 per step at 128).
// Fix: the effect PRNG instead of micros() per LED.
void fxLegacyRandCyc(Fx& fx) {
    const uint16_t n = fx.n;
    uint8_t* idx = fx.alloc<uint8_t>(n);
    if (!idx) { fallback(fx); return; }
    Rng& r = *fx.rng;
    if (fx.call == 0)
        for (uint16_t i = 0; i < n; ++i) idx[i] = r.u8();
    for (uint16_t k = fx.steps(kStepMs); k--;) {
        for (uint16_t i = 0; i < n; ++i) {
            fx.px[i] = fx.color(idx[i]);
            idx[i] = uint8_t(idx[i] + ((uint32_t(r.u8()) * fx.intensity) >> 13));
        }
    }
}

// ---------------------------------------------------------------- Fly (anim_fly.h)
// The strip scrolls one LED per step; fading pulses launch at one end.
// Intensity: launch rate. Fix: uint16 launch position (works above 256 LEDs).
void fxLegacyFly(Fx& fx) {
    struct S { uint8_t tail, every, phase; int8_t dir; Rgb cur; };
    S* s = fx.alloc<S>();
    if (!s) { fallback(fx); return; }
    Rng& r = *fx.rng;
    const uint16_t n = fx.n;
    if (fx.call == 0) {
        s->tail = uint8_t(r.range(2, 15));
        s->every = uint8_t(r.range(5, 15));
        s->dir = int8_t(r.dir());
        s->phase = 0;
    }
    const uint32_t chance = byIx(256u / s->every, fx.intensity);
    for (uint16_t k = fx.steps(kStepMs); k--;) {
        uint16_t launch;
        if (s->dir > 0) {
            launch = uint16_t(n - 1);
            for (uint16_t i = 1; i < n; ++i) fx.px[i - 1] = fx.px[i];
        } else {
            launch = 0;
            for (uint16_t i = uint16_t(n - 1); i > 0; --i) fx.px[i] = fx.px[i - 1];
        }
        if (r.below(256) < chance) {
            s->cur = fx.pal->rndInterp(r);
            s->phase = s->tail;
        }
        fx.px[launch] = mulDiv(s->cur, s->phase, s->tail);
        if (s->phase > 0) --s->phase;
    }
}

// ---------------------------------------------------------------- Assemble (anim_assemble.h)
// A palette gradient assembles LED by LED in random order, glows, then disassembles.
// Intensity: pace (0.2x .. 1.8x; at 128 one LED per step up to 127 LEDs, more on longer strips).
// Fixes: uint16 permutation (works above 256 LEDs); state fully reset on start; long strips
// place several LEDs per step so a cycle fits the scene; sets busy until the cycle ends.
void fxLegacyAssemble(Fx& fx) {
    struct S { Glow g; uint8_t phase; uint16_t pos; uint16_t acc; };
    S* s = fx.alloc<S>();
    const uint16_t n = fx.n;
    uint16_t* seq = fx.alloc<uint16_t>(n);
    Rgb* tgt = fx.alloc<Rgb>(n);
    if (!s || !seq || !tgt) { fallback(fx); return; }
    Rng& r = *fx.rng;
    if (fx.call == 0) {
        const int inc = (1 + (r.u8() >> 5)) * r.dir();
        uint8_t p = 0;
        for (uint16_t i = 0; i < n; ++i) {
            tgt[i] = fx.color(p);
            p = uint8_t(p + inc);
        }
        for (uint16_t i = 0; i < n; ++i) seq[i] = i;
        shuffle(seq, n, r);
        s->g.setup(r);
        s->phase = 0;
        s->pos = 0;
    }
    // pace in Q8 LEDs per step, so it also works below one LED per step (short strips)
    const uint32_t perQ8 = (256u + n * 2u) * (32u + fx.intensity) / 160u;
    const uint32_t per = perQ8 >> 8 ? perQ8 >> 8 : 1;
    const uint32_t glowSteps = uint32_t(n) * 128u / perQ8;
    for (uint16_t k = fx.steps(kStepMs * 2); k--;) {
        s->acc = uint16_t(s->acc + perQ8);
        const uint32_t now = s->acc >> 8;   // LEDs to place this step (0 while slow)
        s->acc &= 0xFF;
        if (s->phase == 0) {
            if (s->pos < n) {
                for (uint32_t c = 0; c < now && s->pos < n; ++c, ++s->pos) fx.px[seq[s->pos]] = tgt[seq[s->pos]];
            } else {
                s->pos = 0;
                s->phase = 1;
            }
        } else if (s->phase == 1) {
            if (s->pos < glowSteps) {
                for (uint16_t i = 0; i < n; ++i) fx.px[i] = s->g.apply(tgt[i], i);
                s->g.run();
                ++s->pos;
            } else {
                s->pos = 0;
                s->phase = 2;
            }
        } else {
            if (s->pos < n) {
                for (uint32_t c = 0; c < now && s->pos < n; ++c, ++s->pos) fx.px[seq[s->pos]] = Rgb();
            } else {
                s->pos = 0;
                s->phase = 0;
            }
        }
    }
    // not busy while the strip is (nearly) empty at the cycle start; 4 steps wide so a 4-step frame cannot skip it
    fx.busy = !(s->phase == 0 && s->pos <= 4 * per);
}

// ---------------------------------------------------------------- RandRun (anim_randrun.h)
// Random colours rotate along the strip with a glow ripple. Intensity: run speed
// (0.20..0.89 LED per step at 128). Fix: Q8.8 position instead of a float add per LED.
void fxLegacyRandRun(Fx& fx) {
    struct S { Glow g; uint32_t pos; uint16_t speed; int8_t dir; };
    S* s = fx.alloc<S>();
    const uint16_t n = fx.n;
    Rgb* tmp = fx.alloc<Rgb>(n);
    if (!s || !tmp) { fallback(fx); return; }
    Rng& r = *fx.rng;
    if (fx.call == 0) {
        s->pos = 0;
        s->speed = uint16_t(r.range(20, 90) * 256 / 100);
        s->dir = int8_t(r.dir());
        for (uint16_t i = 0; i < n; ++i) tmp[i] = fx.pal->rndInterp(r);
        s->g.setup(r);
    }
    const uint32_t len = uint32_t(n) << 8;
    const uint32_t sp = byIx(s->speed, fx.intensity) % len;
    for (uint16_t k = fx.steps(kStepMs); k--;) {
        s->pos = s->dir > 0 ? (s->pos + sp) % len : (s->pos + len - sp) % len;
        const uint16_t off = uint16_t(s->pos >> 8);
        for (uint16_t i = 0; i < n; ++i) {
            uint32_t j = uint32_t(i) + off;
            if (j >= n) j -= n;
            fx.px[i] = s->g.apply(tmp[j], i);
        }
        s->g.run();
    }
}
