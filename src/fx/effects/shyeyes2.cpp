// Shy Eyes & Firefly 2: a pair of eyes in the middle follows a firefly with its pupils; when the
// firefly comes too close the eyes go wide, blink twice and shut, the firefly darts away, the eyes
// reopen slowly.
//
// New payoff: now and then a firefly hovers right between the two eyes. Both pupils cross onto it
// for about a second, then it sneezes: the eye whites swell brighter for a moment (about 80 ms at
// the top, softly in and out) and the firefly is blown away at three times its normal speed.
//
// Speed = pace of everything. Effect = number of fireflies (1..3). Palette = firefly colours.
#include "fx/fun.h"

namespace {

using fun::Eye;

// Eye size for the strip: 5-LED eyes from 60 LEDs, smaller below; `single` = no room for two eyes.
struct Geo {
    int32_t eyeW, gap, pairW;   // LEDs
    bool single;
};
Geo geo(uint16_t n) {
    Geo g;
    g.eyeW = n >= 60 ? 5 : n >= 24 ? 3 : 1;
    g.gap = g.eyeW >= 5 ? 3 : g.eyeW == 3 ? 2 : 1;
    g.pairW = 2 * g.eyeW + g.gap;
    g.single = n < g.pairW;
    return g;
}

// Q8 step for "full travel in fullMs", from this frame's dt, at least 1
int32_t rate(const Fx& fx, int32_t full, uint16_t fullMs) {
    const int32_t s = int32_t(fx.dt) * full / fullMs;
    return s > 0 ? s : 1;
}

bool due(uint32_t now, uint32_t at) { return int32_t(now - at) >= 0; }

struct Fly {
    int32_t x, v, tx;
    uint16_t phase;
    uint8_t ready, dart;
};
struct Shy {
    uint32_t t0;
    int32_t w;
    int16_t look, open;
    uint32_t sneezeAt, sT0;   // next sneeze event / start of its current phase
    uint8_t state, armed, ready, near;
    uint8_t sPhase, cross;    // sneeze phase (0 none), pupils crossed 0..255
};
enum ShyState : uint8_t { CALM, WIDE, BLINK2, SHUT, REOPEN };
enum SneezePhase : uint8_t { S_NONE, S_COME, S_HOVER, S_ACHOO };
constexpr uint16_t kHoverMs = 1000;   // pupils crossed on the firefly
constexpr uint16_t kAchooMs = 520;    // sneeze phase: whites swell, firefly flies off
constexpr uint8_t kMaxFlies = 3;
constexpr uint16_t kFlashMs = 2200;

void newTarget(Fx& fx, Fly& f) { f.tx = int32_t(fx.rnd(fx.n)) * 256 + 128; }
}  // namespace

void fxShyEyes2(Fx& fx) {
    Shy* s = fx.alloc<Shy>();
    Fly* fl = fx.alloc<Fly>(kMaxFlies);
    if (!s || !fl) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    m8::fill(fx.px, fx.n, Rgb());
    const uint16_t n = fx.n;
    const uint32_t now = fx.now;
    const Geo g = geo(n);
    const bool eyes = n >= 20;
    const int32_t ec = int32_t(n) * 128;
    const uint8_t flies = uint8_t(1 + fx.intensity * 3u / 256u);
    const int32_t cruise = int32_t(n) * 256 / 6;   // crosses the strip in ~6 s
    if (!s->ready) { s->ready = 1; s->open = 255; s->armed = 1; s->w = g.eyeW * 256; s->sneezeAt = now + 4000 + fx.rnd(3000); }

    // fireflies wander, slowing near their target
    int32_t nearest = 1 << 30;
    for (uint8_t k = 0; k < flies; ++k) {
        Fly& f = fl[k];
        if (!f.ready) {
            f.ready = 1;
            f.x = (k & 1) ? int32_t(n) * 256 - 512 : 512;
            f.phase = uint16_t(fx.rnd(kFlashMs));
            newTarget(fx, f);
        }
        int32_t d = f.tx - f.x;
        const bool held = k == 0 && (s->sPhase == S_COME || s->sPhase == S_HOVER);   // the sneezing firefly keeps its spot
        if (!held && (d < 0 ? -d : d) < 256) { f.dart = 0; newTarget(fx, f); d = f.tx - f.x; }
        const int32_t top = f.dart == 2 ? cruise * 3 : f.dart ? cruise * 5 / 2 : cruise;   // 2 = blown away by a sneeze
        int32_t want = d * 2;   // slow down over the last half second
        if (want > top) want = top;
        if (want < -top) want = -top;
        f.v = fun::approach(f.v, want, int32_t(fx.dt) * top * 3 / 1000 + 1);
        f.x += f.v * int32_t(fx.dt) / 1000;
        const int32_t dist = f.x > ec ? f.x - ec : ec - f.x;
        if (dist < (nearest < 0 ? -nearest : nearest)) { nearest = f.x - ec; s->near = k; }
        const uint16_t t = uint16_t((now + f.phase) % kFlashMs);
        const uint8_t glow = t < 900 ? m8::sin8(uint8_t(t * 128u / 900u)) : 0;
        const uint8_t b = uint8_t(28 + m8::scale8(glow, 227));
        const Rgb c = fx.color(uint8_t(40 + k * 70)).maxBright();
        fun::blob(fx, f.x, 1024, c.scaled(uint8_t(b / 6)), true);   // halo
        fun::blob(fx, f.x, 360, c.scaled(b), true);
    }
    for (uint8_t k = flies; k < kMaxFlies; ++k) fl[k].ready = 0;
    if (!eyes) return;

    const int32_t dist = nearest < 0 ? -nearest : nearest;
    const int32_t close = (g.pairW / 2 + 6) * 256;
    const uint32_t t = now - s->t0;

    // sneeze event: a firefly comes between the eyes, both pupils cross onto it, then achoo
    Fly& sf = fl[0];
    const uint32_t st = now - s->sT0;
    uint8_t boost = 0;   // eye whites swell brighter during the sneeze
    switch (s->sPhase) {
    case S_NONE:
        if (s->state == CALM && due(now, s->sneezeAt)) { s->sPhase = S_COME; s->sT0 = now; s->armed = 0; sf.dart = 0; }
        break;
    case S_COME:
        sf.tx = ec;
        if (s->state != CALM || st > 7000) { s->sPhase = S_NONE; s->sneezeAt = now + 6000; }   // gave up
        else if ((sf.x > ec ? sf.x - ec : ec - sf.x) < 384) { s->sPhase = S_HOVER; s->sT0 = now; }
        break;
    case S_HOVER:
        sf.tx = ec;
        if (st >= kHoverMs) {
            const bool right = fx.rng->coin();   // blown to a strip end at 3x speed
            s->sPhase = S_ACHOO;
            s->sT0 = now;
            sf.dart = 2;
            sf.tx = right ? int32_t(n) * 256 - 256 : 256;
            sf.v = (right ? 1 : -1) * cruise;
        }
        break;
    default:   // S_ACHOO: whites in over 60 ms, held 80 ms, out over 300 ms
        boost = st < 60 ? uint8_t(st * 255 / 60) : st < 140 ? 255 : st < 440 ? uint8_t(255 - (st - 140) * 255 / 300) : 0;
        if (st >= kAchooMs) { s->sPhase = S_NONE; s->sneezeAt = now + uint32_t(fx.rng->range(9000, 20000)); }
        break;
    }
    const uint8_t crossT = (s->sPhase == S_HOVER || (s->sPhase == S_ACHOO && st < 160)) ? 255 : 0;
    s->cross = uint8_t(fun::approach(s->cross, crossT, rate(fx, 255, 250)));

    int32_t openT = 255, wT = g.eyeW * 256;
    switch (s->state) {
    case CALM:
        if (dist > close + 10 * 256) s->armed = 1;
        if (s->armed && s->sPhase == S_NONE && dist < close) { s->state = WIDE; s->t0 = now; s->armed = 0; }
        break;
    case WIDE:
        wT = (g.eyeW + 2) * 256;
        if (t >= 250) { s->state = BLINK2; s->t0 = now; }
        break;
    case BLINK2:
        openT = (t < 100 || (t >= 200 && t < 300)) ? 0 : 255;
        if (t >= 400) {
            s->state = SHUT;
            s->t0 = now;
            Fly& f = fl[s->near < flies ? s->near : 0];   // the firefly darts to the far end
            f.dart = 1;
            f.tx = f.x < ec ? 256 : int32_t(n) * 256 - 256;
        }
        break;
    case SHUT:
        openT = 0;
        if (t >= 1500) { s->state = REOPEN; s->t0 = now; }
        break;
    default:   // REOPEN
        openT = int32_t(t > 1000 ? 1000 : t) * 255 / 1000;
        if (t >= 1000) s->state = CALM;
        break;
    }
    s->open = int16_t(s->state == REOPEN ? openT : fun::approach(s->open, openT, rate(fx, 255, 50)));
    s->w = fun::approach(s->w, wT, rate(fx, 256, 120));
    int32_t lookT = nearest * 256 / (int32_t(n) * 256 / 3 + 1);
    if (lookT > 240) lookT = 240;
    if (lookT < -240) lookT = -240;
    s->look = int16_t(fun::approach(s->look, lookT, rate(fx, 256, 200)));

    Eye e;
    e.w = s->w;
    e.pupil = g.eyeW >= 5 ? 384 : 256;
    e.open = uint8_t(s->open);
    e.white = e.white.lerp(Rgb(200, 153, 100), boost);
    const int32_t off = (g.gap * 256 + s->w) / 2;
    for (uint8_t k = 0; k < 2; ++k) {
        // crossed pupils: the left eye looks right, the right eye looks left, both at the firefly between them
        e.look = int16_t((int32_t(s->look) * (255 - s->cross) + (k ? -240 : 240) * int32_t(s->cross)) / 255);
        e.x = ec + (k ? off : -off);
        fun::drawEye(fx, e);
    }
}
