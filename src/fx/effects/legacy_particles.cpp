// ESPurna garland animations, ported (code/espurna/garland/animations/anim_*.h):
// Comets, Dolphins, Salut, Fountain — the particle effects.
//
// The old code kept particles in std::list / std::vector with `new Color[len]` per respawn.
// Here every particle lives in a fixed pool in the effect arena and its colours are computed
// on the fly: no heap. Positions are Q8.8 fixed point instead of float.
#include "fx/fx.h"

namespace {

constexpr uint16_t kStepMs = 23;
const Rgb kWhite(0xFFFFFF);

inline uint32_t byIx(uint32_t v, uint8_t ix) { return v * ix / 128u; }
inline uint8_t poolCount(uint32_t base, uint8_t ix, uint8_t max) {
    uint32_t c = byIx(base, ix);
    return uint8_t(c < 1 ? 1 : (c > max ? max : c));
}
inline Rgb mulDiv(Rgb c, uint32_t num, uint32_t den) {
    return Rgb(uint8_t(c.r * num / den), uint8_t(c.g * num / den), uint8_t(c.b * num / den));
}
inline void fallback(Fx& fx) { m8::fill(fx.px, fx.n, fx.color(0)); }

}  // namespace

// ---------------------------------------------------------------- Comets (anim_comets.h)
// Comets of length 10..29 fly at 0.4..1.9 LED per step, respawning when off the strip.
// Intensity: number of comets (5 at 128, 1..10). Fix: fixed pool, no heap per respawn.
namespace {
struct Comet { int32_t head; uint16_t speed; int8_t dir; uint8_t len; Rgb color; };
void spawnComet(Comet& c, Fx& fx) {
    Rng& r = *fx.rng;
    const int32_t n = fx.n;
    c.dir = int8_t(r.dir());
    c.len = uint8_t(r.range(10, 30));
    c.speed = uint16_t(r.range(4, 20) * 256 / 10);
    c.head = (c.dir > 0 ? r.range(0, n / 2) : r.range(n / 2, n)) * 256;
    c.color = fx.pal->rndInterp(r);
}
}  // namespace

void fxLegacyComets(Fx& fx) {
    constexpr uint8_t kMax = 10;
    Comet* c = fx.alloc<Comet>(kMax);
    if (!c) { fallback(fx); return; }
    const int32_t n = fx.n;
    const uint8_t count = poolCount(5, fx.intensity, kMax);
    for (uint16_t k = fx.steps(kStepMs); k--;) {
        m8::fill(fx.px, fx.n, Rgb());
        for (uint8_t q = 0; q < count; ++q) {
            Comet& m = c[q];
            if (m.len == 0) spawnComet(m, fx);
            const int32_t back = -int32_t(m.dir) * 256;        // one LED towards the tail, Q8.8
            const int32_t head = m.head / 256;
            const int32_t tail = (m.head + int32_t(m.len) * back) / 256;
            if ((head < 0 && tail < 0) || (head >= n && tail >= n)) spawnComet(m, fx);
            for (int32_t l = 0; l < m.len; ++l) {
                const int32_t p = (m.head + l * back) / 256;
                if (p >= 0 && p < n) fx.px[p] = mulDiv(m.color, uint32_t(m.len - l), m.len);
            }
            m.head += int32_t(m.speed) * m.dir;
        }
    }
}

// ---------------------------------------------------------------- Dolphins (anim_dolphins.h)
// Triangular bumps emerge, travel their own length and dive; a finished one is replaced
// only where a new one fits. Intensity: number of dolphins (5 at 128, 1..10).
// Fixes: LED 0 is lit (was `j > 0`); fixed pool, no heap per respawn attempt.
namespace {
struct Dolphin { int16_t head, start; uint8_t len, speed; int8_t dir; bool done; Rgb color; };
void makeDolphin(Dolphin& d, Fx& fx) {
    Rng& r = *fx.rng;
    const int32_t n = fx.n;
    d.done = false;
    d.len = uint8_t(r.range(10, 30));
    d.speed = uint8_t(r.range(1, 3));
    d.dir = int8_t(r.dir());
    d.head = 0;
    d.start = int16_t(d.dir > 0 ? r.range(0, n - d.len) : r.range(d.len, n));
    d.color = fx.pal->rndInterp(r);
}
Rgb dolphinPoint(const Dolphin& d, int32_t i) {
    const int32_t half = d.len / 2;
    const int32_t nth = i > half ? d.len - i : i;
    return mulDiv(d.color, uint32_t(nth), uint32_t(half));
}
void runDolphin(Dolphin& d, Fx& fx, uint8_t* occ) {
    if (d.done) return;
    const int32_t n = fx.n;
    int32_t p = 0;
    for (int32_t i = 0; i < d.len; ++i) {
        p = d.head - i;
        if (p >= 0 && p < d.len) {
            const int32_t j = d.start + p * d.dir;
            if (j >= 0 && j < n) fx.px[j] = dolphinPoint(d, i);
        }
    }
    d.head = int16_t(d.head + d.speed);
    if (p >= d.len) { d.done = true; return; }
    for (int32_t i = p < 0 ? 0 : p; i < d.len; ++i) {
        const int32_t j = d.start + i * d.dir;
        if (j >= 0 && j < n) occ[j] = 1;
    }
}
bool dolphinFits(const Dolphin& d, uint16_t n, const uint8_t* occ) {
    for (int32_t i = 0; i < d.len; ++i) {
        const int32_t j = d.start + i * d.dir;
        if (j >= 0 && j < n && occ[j]) return false;
    }
    return true;
}
}  // namespace

void fxLegacyDolphins(Fx& fx) {
    constexpr uint8_t kMax = 10;
    Dolphin* d = fx.alloc<Dolphin>(kMax);
    const uint16_t n = fx.n;
    uint8_t* occ = fx.alloc<uint8_t>(n);
    if (!d || !occ) { fallback(fx); return; }
    const uint8_t count = poolCount(5, fx.intensity, kMax);
    if (fx.call == 0)
        for (uint8_t q = 0; q < count; ++q) makeDolphin(d[q], fx);
    for (uint16_t k = fx.steps(kStepMs * 3); k--;) {
        m8::fill(fx.px, n, Rgb());
        memset(occ, 0, n);
        for (uint8_t q = 0; q < count; ++q) {
            if (d[q].len == 0) d[q].done = true;   // a slot just enabled by the slider
            runDolphin(d[q], fx, occ);
        }
        for (uint8_t q = 0; q < count; ++q) {
            if (!d[q].done) continue;
            for (uint8_t t = 1; t < 5; ++t) {
                Dolphin nd;
                makeDolphin(nd, fx);
                if (dolphinFits(nd, n, occ)) { d[q] = nd; break; }
            }
        }
    }
}

// ---------------------------------------------------------------- Salut (anim_salut.h)
// A firework: 30..39 sparks burst from a random centre, slow down, fade, and sometimes
// flash white as they die. Intensity: number of sparks.
// Fixes: works on <= 30 LEDs (centre margin shrinks with the strip; was empty at <= 15);
// fixed pool, no 1 KB heap per shot.
namespace {
struct Spark { int32_t pos; int16_t speed; uint8_t dec; int8_t dir; Rgb color; bool done; };
struct Shot { uint8_t num; Spark s[64]; };
void newShot(Shot& sh, Fx& fx) {
    Rng& r = *fx.rng;
    const int32_t n = fx.n;
    uint32_t num = byIx(uint32_t(r.range(30, 40)), fx.intensity);
    sh.num = uint8_t(num < 1 ? 1 : (num > 64 ? 64 : num));
    const int32_t margin = n > 30 ? 15 : n / 4;
    const int32_t center = r.range(margin, n - margin);
    for (uint8_t i = 0; i < sh.num; ++i) {
        Spark& p = sh.s[i];
        p.speed = int16_t(r.range(1, 25) * 256 / 10);
        p.dec = uint8_t(r.range(1, 3) * 256 / 10);
        p.dir = int8_t(r.dir());
        p.color = fx.pal->rndInterp(r);
        p.pos = center * 256;
        p.done = false;
    }
}
}  // namespace

void fxLegacySalut(Fx& fx) {
    Shot* sh = fx.alloc<Shot>();
    if (!sh) { fallback(fx); return; }
    Rng& r = *fx.rng;
    const int32_t n = fx.n;
    if (fx.call == 0) newShot(*sh, fx);
    for (uint16_t k = fx.steps(kStepMs); k--;) {
        m8::fill(fx.px, fx.n, Rgb());
        bool alive = false;
        for (uint8_t i = 0; i < sh->num; ++i) {
            Spark& p = sh->s[i];
            if (p.done) continue;
            alive = true;
            if (p.pos < 0 || p.pos >= n * 256) { p.done = true; continue; }
            const int32_t at = p.pos / 256;
            fx.px[at] = p.color;
            if (p.speed > 0) {
                p.pos += int32_t(p.speed) * p.dir;
                p.speed = int16_t(p.speed - p.dec);
            } else {
                p.color.fade(5);
                if (p.color.isBlack()) {
                    if (r.below(10) > 8) fx.px[at] = kWhite;
                    p.done = true;
                }
            }
        }
        if (!alive) newShot(*sh, fx);
    }
}

// ---------------------------------------------------------------- Fountain (anim_fountain.h)
// Short multicolour fountains open outward (or close inward) around a random point.
// Intensity: number of fountains (3 at 128, 1..6).
// Fixes: every write is bounds-checked (was memory corruption on <= 18 LEDs); the free-space
// test rejects a side that is occupied (`||`, was `&&`, so fountains overlapped); fixed pool.
namespace {
struct Fountain { int16_t head, start; uint8_t len, speed; int8_t dir; bool done; Rgb pts[9]; };
void makeFountain(Fountain& f, Fx& fx) {
    Rng& r = *fx.rng;
    const int32_t n = fx.n;
    f.done = false;
    f.len = uint8_t(r.range(5, 10));
    f.speed = uint8_t(r.range(1, 3));
    f.dir = 1;
    f.head = 0;
    f.start = int16_t(r.range(f.len, n - f.len));
    if (r.below(10) > 5) {
        f.start = int16_t(n - f.start - 1);
        f.dir = -1;
    }
    for (uint8_t i = 0; i < f.len; ++i) f.pts[i] = fx.pal->rndInterp(r);
}
inline void put(Fx& fx, int32_t j, Rgb c) { if (j >= 0 && j < fx.n) fx.px[j] = c; }
inline void mark(uint8_t* occ, uint16_t n, int32_t j) { if (j >= 0 && j < n) occ[j] = 1; }
inline bool taken(const uint8_t* occ, uint16_t n, int32_t j) { return j >= 0 && j < n && occ[j]; }
void runFountain(Fountain& f, Fx& fx, uint8_t* occ) {
    if (f.done) return;
    int32_t p = 0;
    for (int32_t i = 0; i < f.len; ++i) {
        p = f.head - i;
        if (p >= 0 && p < f.len) {
            if (f.dir == 1) {
                put(fx, f.start + p, f.pts[i]);
                put(fx, f.start - p, f.pts[i]);
            } else {
                put(fx, f.start + f.len - p, f.pts[i]);
                put(fx, f.start - f.len + p, f.pts[i]);
            }
        }
    }
    f.head = int16_t(f.head + f.speed);
    if (p >= f.len) { f.done = true; return; }
    for (int32_t i = p < 0 ? 0 : p; i < f.len; ++i) {
        mark(occ, fx.n, f.start + i);
        mark(occ, fx.n, f.start - i);
    }
}
bool fountainFits(const Fountain& f, uint16_t n, const uint8_t* occ) {
    for (int32_t i = 0; i < f.len; ++i)
        if (taken(occ, n, f.start + i) || taken(occ, n, f.start - i)) return false;
    return true;
}
}  // namespace

void fxLegacyFountain(Fx& fx) {
    constexpr uint8_t kMax = 6;
    Fountain* f = fx.alloc<Fountain>(kMax);
    const uint16_t n = fx.n;
    uint8_t* occ = fx.alloc<uint8_t>(n);
    if (!f || !occ) { fallback(fx); return; }
    const uint8_t count = uint8_t(1 + fx.intensity * 5u / 256u);   // 1..5, even steps
    if (fx.call == 0)
        for (uint8_t q = 0; q < count; ++q) makeFountain(f[q], fx);
    for (uint16_t k = fx.steps(kStepMs * 4); k--;) {
        m8::fill(fx.px, n, Rgb());
        memset(occ, 0, n);
        for (uint8_t q = 0; q < count; ++q) {
            if (f[q].len == 0) f[q].done = true;   // a slot just enabled by the slider
            runFountain(f[q], fx, occ);
        }
        for (uint8_t q = 0; q < count; ++q) {
            if (!f[q].done) continue;
            for (uint8_t t = 1; t < 5; ++t) {
                Fountain nf;
                makeFountain(nf, fx);
                if (fountainFits(nf, n, occ)) { f[q] = nf; break; }
            }
        }
    }
}
