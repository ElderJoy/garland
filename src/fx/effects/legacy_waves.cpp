// ESPurna garland animations, ported (code/espurna/garland/animations/anim_waves.h +
// color_wave.h): Long Waves, Short Waves, Wave Comets, Cross Waves.
//
// A wave grows from one end; LED colour depends on its distance to the head: clean palette
// bands or a palette run, with an optional triangular (wave) or sawtooth (comet) fade.
// Fixes: Q8.8 head that wraps by an exact pattern period (was a float growing without bound,
// UB after ~14 min); unique names; integer 50 % blend for Cross Waves; no pixel cache needed.
#include <new>

#include "fx/fx.h"

namespace {

constexpr uint16_t kStepMs = 23;
constexpr uint8_t kEspurnaPalettes = 14;   // the first 14 lines of palettes.def (ESPurna pals[])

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
    uint8_t k(uint16_t i) const {
        const int8_t b = int8_t(uint8_t(phase + uint8_t(i) * freq));
        const int a = b < 0 ? -int(b) : int(b);
        return uint8_t(127 + (a >> 1));
    }
    void run() { phase = uint8_t(phase + spd); }
};

inline void fallback(Fx& fx) { m8::fill(fx.px, fx.n, fx.color(0)); }

struct Wave {
    uint32_t head;      // Q8.8, LEDs from the start end
    uint16_t speed;     // Q8.8 LEDs per step
    uint16_t baseLen;   // wave length at intensity 128
    uint8_t fade;       // 0 none .. 255 to black
    bool comet, clean;
    int8_t dir;
};

void initWave(Wave& w, uint16_t n, uint16_t len, bool clean, uint8_t fade, bool comet, int32_t speedTenths,
              int8_t dir, bool startEmpty) {
    w.head = startEmpty ? 0 : uint32_t(n - 1) << 8;
    w.speed = uint16_t(speedTenths * 256 / 10);
    w.baseLen = len;
    w.fade = fade;
    w.comet = comet;
    w.clean = clean;
    w.dir = dir;
}

inline uint16_t waveLen(const Wave& w, uint8_t ix) {
    const uint32_t l = uint32_t(w.baseLen) * ix / 128u;
    return uint16_t(l < 2 ? 2 : (l > 400 ? 400 : l));
}

// ColorWave::getLedColor
Rgb waveColor(const Wave& w, const Palette& pal, uint16_t n, uint16_t len, uint16_t i) {
    const uint32_t real = w.dir > 0 ? i : uint32_t(n - 1 - i);
    if ((real << 8) > w.head) return Rgb();
    const uint32_t dist = (w.head >> 8) - real;
    const uint32_t span = uint32_t(len) * n;
    Rgb c = w.clean ? pal.clean(uint16_t((dist / len) % pal.cleanCount()))
                    : pal.at(uint8_t(((dist % span) * 5120u) / span));   // = dist*256*20/len/n, mod 256
    const uint8_t step = w.comet ? uint8_t(255 / len) : uint8_t(uint32_t(w.fade) * 2 / len);
    if (step) {
        const int32_t m = int32_t(dist % len);
        const int32_t x = w.comet ? m : (len / 2 - m < 0 ? m - len / 2 : len / 2 - m);
        const int32_t dim = int32_t(step) * x;
        c = c.scaled(uint8_t(dim >= 255 ? 0 : 255 - dim));
    }
    return c;
}

// ColorWave::move, plus a wrap by a whole pattern period (bands, palette run and fade all repeat)
void moveWave(Wave& w, uint16_t n, uint16_t len, uint8_t ncl) {
    w.head += w.speed;
    const uint32_t period = uint32_t(len) * n * ncl;
    const uint32_t h = w.head >> 8;
    if (h >= n + period) w.head = ((n + (h - n) % period) << 8) | (w.head & 0xFF);
}

enum class Kind : uint8_t { Long, Short, Comet };

struct Single { Glow g; Wave w; };

void runSingle(Fx& fx, Kind kind) {
    Single* s = fx.alloc<Single>();
    if (!s) { fallback(fx); return; }
    Rng& r = *fx.rng;
    const uint16_t n = fx.n;
    if (fx.call == 0) {
        if (kind == Kind::Long) {
            const uint16_t len = uint16_t(r.range(50, 100));
            const bool clean = r.below(10) > 7;
            const int32_t sp = r.range(5, 15);
            initWave(s->w, n, len, clean, 0, false, sp, int8_t(r.dir()), false);
        } else if (kind == Kind::Short) {
            const uint16_t len = uint16_t(r.range(10, 30));
            const bool clean = r.below(10) > 7;
            const uint8_t fade = fx.pal->bright() ? uint8_t(r.range(180, 220)) : 0;
            const int32_t sp = r.range(5, 15);
            initWave(s->w, n, len, clean, fade, false, sp, int8_t(r.dir()), false);
        } else {
            const uint16_t len = uint16_t(r.range(10, 40));
            const bool clean = r.below(10) > 5;
            const int32_t sp = r.range(5, 15);
            initWave(s->w, n, len, clean, 0, true, sp, int8_t(r.dir()), false);
        }
        s->g.setup(r);
    }
    const uint16_t len = waveLen(s->w, fx.intensity);
    for (uint16_t k = fx.steps(kStepMs); k--;) {
        for (uint16_t i = 0; i < n; ++i) {
            const Rgb c = waveColor(s->w, *fx.pal, n, len, i);
            fx.px[i] = kind == Kind::Long ? c.scaled(s->g.k(i)) : c;
        }
        moveWave(s->w, n, len, fx.pal->cleanCount());
        if (kind == Kind::Long) s->g.run();
    }
}

}  // namespace

// Long bands, no fade, glow ripple. Intensity: wave length (50..99 LEDs at 128).
void fxLegacyLongWaves(Fx& fx) { runSingle(fx, Kind::Long); }
// Short waves (10..29 LEDs at 128), fading between waves on bright palettes. Intensity: wave length.
void fxLegacyShortWaves(Fx& fx) { runSingle(fx, Kind::Short); }
// Sawtooth-faded comet trains (10..39 LEDs at 128). Intensity: tail length.
void fxLegacyWaveComets(Fx& fx) { runSingle(fx, Kind::Comet); }

// Two waves (each a wave or a comet train) cross in opposite directions, each with its own
// random ESPurna palette; the scene palette only decides the fade depth (as before).
// Intensity: wave length (10..49 LEDs at 128).
void fxLegacyCrossWaves(Fx& fx) {
    struct S { Wave w[2]; };
    S* s = fx.alloc<S>();
    Palette* pals = fx.alloc<Palette>(2);
    if (!s || !pals) { fallback(fx); return; }
    Rng& r = *fx.rng;
    const uint16_t n = fx.n;
    if (fx.call == 0) {
        const uint8_t npal = pal::count() < kEspurnaPalettes ? pal::count() : kEspurnaPalettes;
        const bool c1 = r.below(100) > 70;
        bool c2 = r.below(100) > 60;
        if (c1) c2 = !c2;
        for (uint8_t q = 0; q < 2; ++q) {
            new (&pals[q]) Palette();
            pals[q].load(uint8_t(r.below(npal)));
            const uint16_t len = uint16_t(r.range(10, 50));
            const bool clean = r.coin();
            const uint8_t fade = r.coin() ? 0 : (fx.pal->bright() ? uint8_t(r.range(180, 220)) : 120);
            const int32_t sp = r.range(5, 20);
            const bool empty = r.coin();
            initWave(s->w[q], n, len, clean, fade, q == 0 ? c1 : c2, sp, int8_t(q == 0 ? 1 : -1), empty);
        }
    }
    const uint16_t l0 = waveLen(s->w[0], fx.intensity), l1 = waveLen(s->w[1], fx.intensity);
    for (uint16_t k = fx.steps(kStepMs); k--;) {
        for (uint16_t i = 0; i < n; ++i) {
            const Rgb a = waveColor(s->w[0], pals[0], n, l0, i);
            const Rgb b = waveColor(s->w[1], pals[1], n, l1, i);
            fx.px[i] = Rgb(m8::avg8(a.r, b.r), m8::avg8(a.g, b.g), m8::avg8(a.b, b.b));
        }
        moveWave(s->w[0], n, l0, pals[0].cleanCount());
        moveWave(s->w[1], n, l1, pals[1].cleanCount());
    }
}
