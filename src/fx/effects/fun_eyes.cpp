// Character effects with eyes: Curious Eyes, Sleepy Face, Shy Eyes & Firefly (our own designs,
// docs/06_ideas_funny_effects.md §2.1, 2.2, 2.5). They share fun::drawEye.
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

// ---------------- Curious Eyes ----------------

enum Mood : uint8_t { IDLE, LOOK, BLINK, WINK, SQUINT, SURPRISE, ROLL, CROSS, NEIGHBOUR };

struct Pair {
    int32_t x, tx;          // centre of the pair and where it drifts to, Q8
    int32_t w;              // current eye width, Q8
    uint32_t t0, moveAt;
    uint16_t dur;
    int16_t look[2], idleLook;
    int16_t open[2];
    uint8_t mood, side, hue, ready;
};

uint16_t idleMs(Fx& fx) {   // intensity: busier eyes
    return uint16_t(uint32_t(fx.rng->range(700, 2600)) * (384u - fx.intensity) / 256u);
}

void setMood(Fx& fx, Pair& q, uint8_t mood, uint8_t side) {
    q.mood = mood;
    q.side = side;
    q.t0 = fx.now;
    switch (mood) {
    case IDLE: q.dur = idleMs(fx); q.idleLook = int16_t(fx.rng->range(-90, 91)); break;
    case LOOK: q.dur = uint16_t(fx.rng->range(900, 2200)); break;
    case BLINK: q.dur = 260; break;
    case WINK: q.dur = 560; break;
    case SQUINT: q.dur = uint16_t(fx.rng->range(1200, 2200)); break;
    case SURPRISE: q.dur = uint16_t(fx.rng->range(900, 1500)); break;
    case ROLL: q.dur = 1100; break;
    case CROSS: q.dur = uint16_t(fx.rng->range(1000, 1700)); break;
    default: q.dur = uint16_t(fx.rng->range(1200, 2400)); break;
    }
}

}  // namespace

// Pairs of cartoon eyes that look around, blink, wink, squint, go wide, roll and cross.
// Intensity = number of pairs (1..4) and how lively they are. Palette = iris colours.
void fxCuriousEyes(Fx& fx) {
    constexpr uint8_t kMax = 4;
    Pair* p = fx.alloc<Pair>(kMax);
    if (!p) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    m8::fill(fx.px, fx.n, Rgb());
    const uint16_t n = fx.n;
    const Geo g = geo(n);
    const uint32_t now = fx.now;

    uint8_t pairs = uint8_t(1 + fx.intensity * 3u / 255u);
    uint16_t fit = uint16_t(n / (g.pairW + 4));
    if (fit < 1) fit = 1;
    if (pairs > fit) pairs = uint8_t(fit);
    if (g.single) pairs = 1;
    const int32_t slot = int32_t(n) * 256 / pairs;
    const int32_t halfPair = g.pairW * 128;

    for (uint8_t i = 0; i < pairs; ++i) {
        Pair& q = p[i];
        int32_t lo = i * slot + halfPair + 256, hi = (i + 1) * slot - halfPair - 256;
        if (hi < lo) lo = hi = i * slot + slot / 2;
        if (!q.ready) {
            q.ready = 1;
            q.x = q.tx = lo + int32_t(fx.rnd(uint32_t(hi - lo + 1)));
            q.w = g.eyeW * 256;
            q.open[0] = q.open[1] = 255;
            q.hue = fx.rng->u8();
            q.moveAt = now + uint32_t(fx.rng->range(1000, 4000));
            setMood(fx, q, IDLE, 0);
        }
        // slow drift inside its own part of the strip
        if (q.x < lo || q.x > hi) q.tx = q.x < lo ? lo : hi;
        if (due(now, q.moveAt)) {
            q.x = fun::approach(q.x, q.tx, rate(fx, 512, 1000));   // 2 LEDs a second
            if (q.x == q.tx) {
                q.tx = lo + int32_t(fx.rnd(uint32_t(hi - lo + 1)));
                q.moveAt = now + uint32_t(fx.rng->range(1500, 6000));
            }
        }

        // next mood
        if (now - q.t0 >= q.dur) {
            if (q.mood != IDLE) {
                setMood(fx, q, IDLE, 0);
            } else {
                const uint8_t r = uint8_t(fx.rnd(100));
                const uint8_t side = uint8_t(fx.rng->coin());
                if (r < 22) setMood(fx, q, BLINK, side);
                else if (r < 40) setMood(fx, q, LOOK, side);
                else if (r < 50) setMood(fx, q, WINK, side);
                else if (r < 60) setMood(fx, q, SQUINT, side);
                else if (r < 68) setMood(fx, q, SURPRISE, side);
                else if (r < 76) setMood(fx, q, ROLL, side);
                else if (r < 84) setMood(fx, q, CROSS, side);
                else if (pairs > 1) {
                    // look at a neighbour; it looks back if it is idle
                    const uint8_t j = i == 0 ? 1 : i == pairs - 1 ? uint8_t(i - 1) : side ? uint8_t(i + 1) : uint8_t(i - 1);
                    setMood(fx, q, NEIGHBOUR, uint8_t(j > i));
                    if (p[j].ready && p[j].mood == IDLE) setMood(fx, p[j], NEIGHBOUR, uint8_t(i > j));
                } else {
                    setMood(fx, q, LOOK, side);
                }
            }
        }

        // targets for this moment of the mood
        const uint32_t pr = uint32_t(now - q.t0) * 256u / (q.dur ? q.dur : 1);
        int32_t lookT[2] = {q.idleLook, q.idleLook};
        int32_t openT[2] = {255, 255};
        int32_t wT = g.eyeW * 256, pupil = g.eyeW >= 5 ? 384 : 256;
        const int32_t far = q.side ? 230 : -230;
        switch (q.mood) {
        case LOOK: case NEIGHBOUR: lookT[0] = lookT[1] = far; break;
        case BLINK: openT[0] = openT[1] = pr < 110 ? 0 : 255; break;
        case WINK: openT[q.side] = pr < 150 ? 0 : 255; lookT[0] = lookT[1] = q.side ? -120 : 120; break;
        case SQUINT: openT[0] = openT[1] = 100; break;
        case SURPRISE: wT = (g.eyeW + 2) * 256; pupil = 200; lookT[0] = lookT[1] = 0; break;
        case ROLL: lookT[0] = lookT[1] = int32_t(pr) * 460 / 256 - 230; openT[0] = openT[1] = 200; break;
        case CROSS: lookT[0] = 220; lookT[1] = -220; break;
        default: break;
        }
        const int32_t lookStep = q.mood == ROLL ? rate(fx, 460, 900) : rate(fx, 256, 140);
        for (uint8_t k = 0; k < 2; ++k) {
            q.look[k] = int16_t(fun::approach(q.look[k], lookT[k], lookStep));
            q.open[k] = int16_t(fun::approach(q.open[k], openT[k], rate(fx, 255, 60)));
        }
        q.w = fun::approach(q.w, wT, rate(fx, 256, 150));

        Eye e;
        e.w = q.w;
        e.pupil = pupil;
        e.iris = fx.color(q.hue).maxBright();
        if (g.single) {
            e.x = int32_t(n) * 128;
            e.w = int32_t(n) * 256;
            e.look = q.look[0];
            e.open = uint8_t(q.open[0]);
            fun::drawEye(fx, e);
            continue;
        }
        const int32_t off = (g.gap * 256 + q.w) / 2;
        for (uint8_t k = 0; k < 2; ++k) {
            e.x = q.x + (k ? off : -off);
            e.look = q.look[k];
            e.open = uint8_t(q.open[k]);
            fun::drawEye(fx, e);
        }
    }
    for (uint8_t i = pairs; i < kMax; ++i) p[i].ready = 0;   // fewer pairs now: re-place them if they come back
}

// ---------------- Sleepy Face ----------------

namespace {
struct Sleepy {
    uint32_t peekAt, peekT0, snoreAt, zT0[3];
    int32_t zX[3];
    int16_t look;
    int16_t open;
    uint8_t ready, lastPhase, peekSide, zOn;
};
constexpr uint16_t kBreathMs = 6000;
constexpr uint16_t kPeekMs = 2600;
constexpr uint16_t kZMs = 2000;

uint32_t peekGap(Fx& fx) { return uint32_t(fx.rng->range(20000, 40000)) * (384u - fx.intensity) / 256u; }
}  // namespace

// Closed eyes over a slowly breathing glow; "Z" puffs drift away on each breath out, now and then
// one eye opens halfway and glances around, rarely a snore. Intensity = how often it peeks.
void fxSleepyFace(Fx& fx) {
    Sleepy* s = fx.alloc<Sleepy>();
    if (!s) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    const uint16_t n = fx.n;
    const uint32_t now = fx.now;
    if (!s->ready) {
        s->ready = 1;
        s->peekAt = now + uint32_t(fx.rng->range(6000, 12000));
        s->snoreAt = now + uint32_t(fx.rng->range(30000, 90000));
        s->peekT0 = now - kPeekMs;
    }

    // breathing glow: in for half the cycle, out for the other half
    const uint8_t phase = uint8_t((now % kBreathMs) * 256u / kBreathMs);
    const uint8_t breath = m8::sin8(uint8_t(phase - 64));   // 0 at the start, top at mid-cycle
    uint8_t bri = uint8_t(20 + m8::scale8(breath, 130));
    const uint32_t sn = now - s->snoreAt;
    if (int32_t(sn) >= 0) {
        if (sn < 100 || (sn >= 160 && sn < 260)) bri = m8::qadd8(bri, 70);   // a snore: two quick pulses
        else if (sn >= 260) s->snoreAt = now + uint32_t(fx.rng->range(30000, 90000));
    }
    for (uint16_t i = 0; i < n; ++i) fx.px[i] = fx.color(uint8_t(uint32_t(i) * 255u / (n > 1 ? n - 1u : 1u))).scaled(bri);
    if (n < 8) return;

    const Geo g = geo(n);
    const int32_t face = int32_t(n) * 256 * 42 / 100;
    const int8_t away = face < int32_t(n) * 128 ? 1 : -1;
    const int32_t off = (g.gap + g.eyeW) * 128;

    // a Z leaves the face as each breath out starts
    if (s->lastPhase < 128 && phase >= 128) {
        for (uint8_t k = 0; k < 3; ++k)
            if (!(s->zOn & (1u << k))) {
                s->zOn = uint8_t(s->zOn | (1u << k));
                s->zT0[k] = now;
                s->zX[k] = face + away * (off + g.eyeW * 128 + 256);
                break;
            }
    }
    s->lastPhase = phase;
    const int32_t travel = (n / 4 < 30 ? n / 4 : 30) * 256;
    for (uint8_t k = 0; k < 3; ++k) {
        if (!(s->zOn & (1u << k))) continue;
        const uint32_t t = now - s->zT0[k];
        if (t >= kZMs) { s->zOn = uint8_t(s->zOn & ~(1u << k)); continue; }
        const int32_t x = s->zX[k] + away * int32_t(int64_t(travel) * t / kZMs);
        const int32_t w = 256 + int32_t(512u * t / kZMs);
        fun::blob(fx, x, w, Rgb(110, 120, 160).scaled(uint8_t(255 - t * 255u / kZMs)), true);
    }

    // peek: one eye opens halfway, glances left and right, closes
    if (due(now, s->peekAt)) {
        s->peekT0 = now;
        s->peekSide = uint8_t(fx.rng->coin());
        s->peekAt = now + kPeekMs + peekGap(fx);
    }
    const uint32_t pt = now - s->peekT0;
    int32_t openT = 0, lookT = 0;
    if (pt < kPeekMs) {
        openT = pt < 2200 ? 130 : 0;
        lookT = pt < 600 ? 0 : pt < 1200 ? -200 : pt < 1800 ? 200 : 0;
    }
    s->open = int16_t(fun::approach(s->open, openT, rate(fx, 130, 300)));
    s->look = int16_t(fun::approach(s->look, lookT, rate(fx, 256, 250)));

    Eye e;
    e.w = g.eyeW * 256;
    e.white = Rgb(110, 85, 55);
    e.pupil = 256;
    e.iris = Rgb(0, 70, 200);
    for (uint8_t k = 0; k < 2; ++k) {
        e.x = face + (k ? off : -off);
        const bool peeking = k == s->peekSide;
        e.open = peeking ? uint8_t(s->open) : 0;
        e.look = peeking ? s->look : 0;
        fun::drawEye(fx, e);
    }
}

// ---------------- Shy Eyes & Firefly ----------------

namespace {
struct Fly {
    int32_t x, v, tx;
    uint16_t phase;
    uint8_t ready, dart;
};
struct Shy {
    uint32_t t0;
    int32_t w;
    int16_t look, open;
    uint8_t state, armed, ready, near;
};
enum ShyState : uint8_t { CALM, WIDE, BLINK2, SHUT, REOPEN };
constexpr uint8_t kMaxFlies = 3;
constexpr uint16_t kFlashMs = 2200;

void newTarget(Fx& fx, Fly& f) { f.tx = int32_t(fx.rnd(fx.n)) * 256 + 128; }
}  // namespace

// A pair of eyes in the middle follows a firefly with its pupils; when the firefly comes too
// close the eyes go wide, blink twice and shut, the firefly darts away, the eyes reopen slowly.
// Intensity = fireflies (1..3). Palette = firefly colours.
void fxShyEyes(Fx& fx) {
    Shy* s = fx.alloc<Shy>();
    Fly* fl = fx.alloc<Fly>(kMaxFlies);
    if (!s || !fl) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    m8::fill(fx.px, fx.n, Rgb());
    const uint16_t n = fx.n;
    const uint32_t now = fx.now;
    const Geo g = geo(n);
    const bool eyes = n >= 20;
    const int32_t ec = int32_t(n) * 128;
    const uint8_t flies = uint8_t(1 + fx.intensity * 2u / 255u);
    const int32_t cruise = int32_t(n) * 256 / 6;   // crosses the strip in ~6 s
    if (!s->ready) { s->ready = 1; s->open = 255; s->armed = 1; s->w = g.eyeW * 256; }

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
        if ((d < 0 ? -d : d) < 256) { f.dart = 0; newTarget(fx, f); d = f.tx - f.x; }
        const int32_t top = f.dart ? cruise * 5 / 2 : cruise;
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
    int32_t openT = 255, wT = g.eyeW * 256;
    switch (s->state) {
    case CALM:
        if (dist > close + 10 * 256) s->armed = 1;
        if (s->armed && dist < close) { s->state = WIDE; s->t0 = now; s->armed = 0; }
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
    e.look = s->look;
    const int32_t off = (g.gap * 256 + s->w) / 2;
    for (uint8_t k = 0; k < 2; ++k) {
        e.x = ec + (k ? off : -off);
        fun::drawEye(fx, e);
    }
}
