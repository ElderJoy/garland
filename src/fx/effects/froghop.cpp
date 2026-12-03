// Frog Hop (replaces Squishy Ball, design approved 2026-12-03). Black water with dim blue-green lily pads, 7-9 LEDs
// apart. On them sit 1-3 green frogs, 3 LEDs each, with a brighter 1-LED head on the side they face. A frog sits 1-2 s,
// then hops to the next pad (400-600 ms): high in the air it is dark and stretched to 4 LEDs, on landing it squashes
// to 2 LEDs and flashes a little brighter for a moment. Sometimes a fly (1 gently flickering LED) buzzes in close; the
// frog's pink tongue shoots out to it and back in 150 ms and the fly is gone. About 1 hop in 8 falls short: the frog
// drops into the water, 4 blue drops splash out and fade, the frog (dim, half under water) swims to the pad and climbs
// on. At the strip ends a frog turns round with a small hop in place; frogs never land on a pad another frog holds.
// Speed = how fast everything happens. Effect = number of frogs (1-3).
#include "fx/fx.h"
#include "fx/fun.h"

using namespace m8;

namespace {

enum : uint8_t { kSit, kHop, kTurn, kTongue, kSwim, kClimb };
constexpr uint8_t kMaxFrogs = 3;
constexpr uint8_t kMaxPads = MAX_LEDS / 7 + 2;
constexpr uint32_t kSquash = 160;       // ms, the landing squash
constexpr uint32_t kTongueMs = 150;     // ms, tongue out and back
constexpr uint32_t kTurnMs = 380;       // ms, a small hop in place to turn round
constexpr uint32_t kSplash = 700;       // ms, the splash drops spread and fade
constexpr uint32_t kClimbMs = 500;      // ms, from dim in the water to normal on the pad
const Rgb kPad = Rgb(0, 15, 11);        // lily pad, dim blue-green
const Rgb kPink = Rgb(255, 60, 120);    // the tongue
const Rgb kDrop = Rgb(40, 110, 255);    // splash drops

struct Frog {
    int32_t x0, x1;          // current move, 1/256 LED (frog centre)
    uint32_t t0, dur;        // current state start and length (ms)
    uint32_t landT;          // when it last landed on a pad (squash)
    uint32_t splashT;        // when it fell in the water
    int32_t splashX;         // where, 1/256 LED
    int32_t flyFrom, flyTo;  // fly path, 1/256 LED (absolute)
    uint32_t flyT0;          // fly appears
    int8_t splashV[4];       // drop speeds, LEDs per second (signed)
    int8_t dir;              // +1 faces up the strip, -1 down
    uint8_t state, pad;      // pad = the pad it sits on, or is heading for (others keep off it)
    bool on, fly, ate;       // active; a fly is coming this sit; the tongue already went
};

struct State {
    uint16_t pad[kMaxPads];  // pad centres, LED index: the pad covers LEDs pad-2 .. pad+1
    uint8_t pads;
    Frog frog[kMaxFrogs];
};

int32_t padX(const State& st, uint8_t p) { return int32_t(st.pad[p]) * 256 + 128; }   // frog centre on pad p

bool padFree(const State& st, uint8_t p, uint8_t self) {
    for (uint8_t k = 0; k < kMaxFrogs; ++k)
        if (k != self && st.frog[k].on && st.frog[k].pad == p) return false;
    return true;
}

void sit(Fx& fx, Frog& f, uint32_t now, uint32_t lo, uint32_t hi, bool mayFly) {
    f.state = kSit;
    f.t0 = now;
    f.dur = uint32_t(fx.rng->range(int32_t(lo), int32_t(hi)));
    f.fly = false;
    f.ate = false;
    if (mayFly && fx.rng->u8() < 80) {                             // about 1 sit in 3 a fly comes near
        const int32_t head = f.x1 + f.dir * 384;
        const int32_t to = head + f.dir * fx.rng->range(3 * 256, 5 * 256 + 1);
        const int32_t from = to + f.dir * fx.rng->range(4 * 256, 8 * 256);
        if (to > 0 && to < (int32_t(fx.n) - 1) * 256) {
            f.fly = true;
            f.flyTo = to;
            f.flyFrom = from;
            f.flyT0 = now;
            if (f.dur < 1400) f.dur = 1400;                        // time for the fly to arrive
        }
    }
}

// next move after sitting: hop to the next pad, turn round at the end, or wait if the pad is taken
void nextMove(Fx& fx, State& st, uint8_t k, uint32_t now) {
    Frog& f = st.frog[k];
    const int32_t t = int32_t(f.pad) + f.dir;
    if (t < 0 || t >= st.pads || (!padFree(st, uint8_t(t), k) && fx.rng->u8() < 100)) {
        f.state = kTurn;                                           // strip end (or a frog ahead): turn round
        f.t0 = now;
        f.dur = kTurnMs;
        return;
    }
    if (!padFree(st, uint8_t(t), k)) { sit(fx, f, now, 600, 1000, false); return; }
    f.pad = uint8_t(t);
    f.x0 = f.x1;
    f.x1 = padX(st, f.pad);
    const int32_t d = (f.x1 > f.x0 ? f.x1 - f.x0 : f.x0 - f.x1) >> 8;
    f.dur = uint32_t(400 + (d - 6) * 40 + fx.rng->range(0, 60));  // 400-600 ms, longer hops take longer
    if (fx.rng->below(8) == 0) {                                   // falls short, into the water
        f.x1 = f.x0 + (f.x1 - f.x0) * fx.rng->range(45, 66) / 100;
        f.dur = f.dur * 3 / 4;
        f.splashT = 0xFFFFFFFF;                                    // marks the short hop until it lands
    }
    f.state = kHop;
    f.t0 = now;
}

// the fly s ms after it appeared: eases in from flyFrom and hovers at flyTo with a small wobble
int32_t flyAt(const Frog& f, uint32_t now) {
    const uint32_t s = now - f.flyT0;
    const uint32_t arrive = f.dur > 600 ? f.dur - 400 : f.dur;
    const uint32_t u = s >= arrive ? 255 : s * 255 / arrive;
    const int32_t wob = (int32_t(sin8(uint8_t(now / 6))) - 128) * 96 / 128 + (int32_t(sin8(uint8_t(now / 11 + 60))) - 128) / 2;
    return f.flyFrom + (f.flyTo - f.flyFrom) * int32_t(ease8InOutQuad(uint8_t(u))) / 255 + wob;
}

// height of a hop (0..255) at u (0..255)
uint8_t arc(uint32_t u, uint8_t top) { return uint8_t(4 * u * (255 - u) / 255 * top / 255); }

// body: len LEDs (1/256) centred at x, head (1 LED) at the front; k = brightness
void drawFrog(Fx& fx, int32_t x, int32_t len, int8_t dir, const Rgb& body, const Rgb& head, uint8_t kb, uint8_t kh) {
    fun::span(fx, x - len / 2, x + len / 2, body.scaled(kb));
    const int32_t front = x + dir * len / 2;
    if (dir > 0) fun::span(fx, front - 256, front, head.scaled(kh));
    else fun::span(fx, front, front + 256, head.scaled(kh));
}

}  // namespace

void fxFrogHop(Fx& fx) {
    for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = Rgb(0, 0, 0);
    State* st = fx.alloc<State>();
    const Rgb green = Rgb(40, 230, 30);
    if (!st || fx.n < 24) {                                        // too short for a pond: a frog hopping to and fro
        const uint32_t u = fx.now % 1500;
        const uint32_t h = u < 500 ? 4 * u * (500 - u) / 500 * 255 / 500 : 0;
        const uint32_t x = fx.n > 1 ? triwave8(uint8_t(fx.now / 24)) * uint32_t(fx.n - 1) / 255 : 0;
        fx.px[x] = green.scaled(uint8_t(255 - h * 180 / 255));
        return;
    }
    const uint32_t now = fx.now;
    if (fx.call == 0) {                                            // lay out the pads: centres 7-9 LEDs apart
        st->pads = 0;
        for (int32_t c = 4; c <= int32_t(fx.n) - 5 && st->pads < kMaxPads; c += fx.rng->range(7, 10))
            st->pad[st->pads++] = uint16_t(c);
    }
    const uint8_t want = uint8_t(1 + fx.intensity * 3u / 256u);

    for (uint8_t k = 0; k < kMaxFrogs; ++k) {                      // frogs come and go with the slider
        Frog& f = st->frog[k];
        if (k >= want || k >= st->pads) { f.on = false; continue; }
        if (f.on) continue;
        uint8_t p = uint8_t(uint32_t(st->pads) * (2 * k + 1) / (2 * want));   // spread out, on a free pad
        for (uint8_t tries = 0; tries < st->pads && !padFree(*st, p, k); ++tries) p = uint8_t((p + 1) % st->pads);
        f = Frog();
        f.on = true;
        f.pad = p;
        f.dir = fx.rng->u8() & 1 ? 1 : -1;
        f.x0 = f.x1 = padX(*st, p);
        f.landT = now - kSquash;
        sit(fx, f, now, 300 + k * 500, 1200 + k * 500, false);
    }

    for (uint8_t p = 0; p < st->pads; ++p)                         // lily pads, 4 LEDs each
        for (int32_t i = st->pad[p] - 2; i <= st->pad[p] + 1; ++i) fx.px[i] = kPad;

    Rgb tint[kMaxFrogs];                                            // green, tinted a little by the palette
    for (uint8_t k = 0; k < kMaxFrogs; ++k) {
        Rgb c = green;
        if (fx.pal->cleanCount() > 0) c = green.lerp(fx.pal->clean(k * 2).maxBright(), 55);
        tint[k] = (c.g > c.r + 40 && c.g > c.b + 40) ? c : green;  // must still read green
    }

    for (uint8_t k = 0; k < kMaxFrogs; ++k) {
        Frog& f = st->frog[k];
        if (!f.on) continue;
        uint32_t e = now - f.t0;
        // ---- state changes ----
        if (f.state == kSit && e >= f.dur) {
            if (f.fly && !f.ate) { f.state = kTongue; f.t0 = now; }
            else nextMove(fx, *st, k, now);
        } else if (f.state == kTongue && e >= kTongueMs) {
            f.ate = true;
            sit(fx, f, now, 500, 900, false);
            f.ate = true;
        } else if (f.state == kTurn && e >= kTurnMs) {
            f.dir = int8_t(-f.dir);
            sit(fx, f, now, 700, 1400, true);
        } else if (f.state == kHop && e >= f.dur) {
            if (f.splashT == 0xFFFFFFFF) {                         // in the water: splash, then swim to the pad
                f.splashT = now;
                f.splashX = f.x1;
                for (uint8_t d = 0; d < 4; ++d) {
                    const int8_t v = int8_t(fx.rng->range(3, 9));
                    f.splashV[d] = d & 1 ? v : int8_t(-v);
                }
                f.state = kSwim;
                f.t0 = now;
                f.x0 = f.x1;
                f.x1 = padX(*st, f.pad);
                const int32_t d = (f.x1 > f.x0 ? f.x1 - f.x0 : f.x0 - f.x1) >> 8;
                f.dur = uint32_t(500 + d * 220);                   // a pause in the splash, then a slow swim
            } else {
                f.landT = now;
                sit(fx, f, now, 1000, 2000, true);
            }
        } else if (f.state == kSwim && e >= f.dur) {
            f.state = kClimb;
            f.t0 = now;
        } else if (f.state == kClimb && e >= kClimbMs) {
            f.landT = now - kSquash;
            sit(fx, f, now, 800, 1500, true);
        }
        e = now - f.t0;

        // ---- splash drops: spread out, slow down and fade ----
        if (f.splashT != 0xFFFFFFFF && f.splashT != 0 && now - f.splashT < kSplash) {
            const uint32_t s = now - f.splashT;
            const uint32_t u = s * 256 / kSplash;                  // 0..255
            const int32_t go = int32_t(u * (512 - u) / 256);        // eases out, 0..256
            const uint8_t b = uint8_t((256 - u) * (256 - u) / 256 * 220 / 256);
            for (uint8_t d = 0; d < 4; ++d)
                fun::blob(fx, f.splashX + int32_t(f.splashV[d]) * go * int32_t(kSplash) / 1000, 256, kDrop.scaled(b), true);
        }

        // ---- the frog ----
        const Rgb body = tint[k], head = tint[k].lerp(Rgb(170, 255, 90), 90);
        int32_t x = f.x1, len = 3 * 256;
        uint8_t kb = 150, kh = 215;                                // sitting brightness: body, head
        int8_t dir = f.dir;
        if (f.state == kHop) {                                     // in the air: dark and stretched at the top
            const uint32_t u = e >= f.dur ? 255 : e * 255 / f.dur;
            x = f.x0 + (f.x1 - f.x0) * int32_t(ease8InOutQuad(uint8_t(u))) / 255;
            const uint8_t h = arc(u, 255);
            len = 3 * 256 + h;
            kb = uint8_t(150 - h * 120 / 255);
            kh = uint8_t(215 - h * 170 / 255);
        } else if (f.state == kTurn) {                             // a small hop in place, the head swaps at the top
            const uint32_t u = e * 255 / kTurnMs;
            const uint8_t h = arc(u, 110);
            kb = uint8_t(150 - h * 120 / 255);
            kh = uint8_t(215 - h * 170 / 255);
            if (u >= 128) dir = int8_t(-f.dir);
        } else if (f.state == kSwim) {                             // dim, half under water
            const uint32_t pause = f.dur > 1000 ? 500 : f.dur / 2;
            const uint32_t u = e < pause ? 0 : (e - pause) * 255 / (f.dur - pause);
            x = f.x0 + (f.x1 - f.x0) * int32_t(u > 255 ? 255 : u) / 255;
            len = 2 * 256;
            kb = 45;
            kh = uint8_t(60 + (sin8(uint8_t(now / 3)) >> 4));      // paddling
        } else if (f.state == kClimb) {                            // climbs on: dim -> normal, 2 -> 3 LEDs
            const uint32_t u = e * 255 / kClimbMs;
            len = 2 * 256 + int32_t(u);
            kb = uint8_t(45 + u * 105 / 255);
            kh = uint8_t(60 + u * 155 / 255);
        }
        if (f.state == kSit || f.state == kTongue) {               // landing squash: 1 LED shorter, +40 brighter
            const uint32_t s = now - f.landT;
            if (s < kSquash) {
                const uint32_t q = 255 - s * 255 / kSquash;
                len = 3 * 256 - int32_t(q);
                kb = uint8_t(kb + q * 40 / 255);
                kh = uint8_t(kh + q * 40 / 255);
            }
        }
        drawFrog(fx, x, len, dir, body, head, kb, kh);

        // ---- fly and tongue ----
        if (f.state == kSit && f.fly && !f.ate) {                  // buzzes in, then hovers near the frog
            const uint32_t s = now - f.flyT0;
            const int32_t fxp = flyAt(f, now);
            const uint8_t fl = uint8_t(150 + (sin8(uint8_t(now / 4)) >> 2) + (sin8(uint8_t(now / 7 + 90)) >> 3));
            const uint8_t in = s < 300 ? uint8_t(s * 255 / 300) : 255;   // fades in, no pop
            fun::blob(fx, fxp, 256, Rgb(150, 140, 70).scaled(fl).scaled(in), true);
        } else if (f.state == kTongue) {                           // tongue tip out to the fly and back
            const int32_t at = flyAt(f, f.t0);                     // where the fly hovered when the tongue went
            const int32_t reach = at - (x + dir * 384);            // signed, from just past the head
            const uint32_t tri = e < kTongueMs / 2 ? e * 255 / (kTongueMs / 2) : (kTongueMs - e) * 255 / (kTongueMs / 2);
            const int32_t tip = x + dir * 384 + reach * int32_t(tri > 255 ? 255 : tri) / 255;
            if (e < kTongueMs / 2) fun::blob(fx, at, 256, Rgb(150, 140, 70).scaled(150), true);   // fly until caught
            fun::blob(fx, tip, 256, kPink);
        }
    }
}
