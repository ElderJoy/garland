// Eyes in the Dark (replaces Halloween Eyes and Curious Eyes). A very faint purple-green fog drifts over the
// whole strip, so it is never dead. In it, 1-4 pairs of eyes open somewhere, each eye 3 LEDs: a bright centre
// (the pupil) between two dim sides. A pair is amber, toxic green or red. It fades in, glows with a slow
// breath, looks around (the pupil glides one LED left or right), blinks once or twice (now and then a quick
// double blink), and leaves with a slow last blink or a fade; a while later it shows up somewhere else.
// Every 10-20 s a warm torch beam sweeps the strip from one end: the eyes shut just before it reaches them and
// open again one by one after it passed, looking after it. Every 3rd sweep one pair is too slow: it goes wide
// (wider, brighter eyes) for a moment, then shuts and is gone.
// Speed = how fast everything happens. Effect = pairs of eyes (1..4). Own colours, the palette is not used.
#include "fx/fx.h"
#include "fx/fun.h"

using namespace m8;

namespace {

constexpr uint8_t kMaxPairs = 4;
enum : uint8_t { kGap, kIn, kHold, kOut };

constexpr uint32_t kFadeIn = 600;          // ms, a pair fades in
constexpr uint32_t kLook = 250;            // ms, the pupil glides one LED
constexpr uint32_t kBlink = 300;           // ms, close 80 + shut 100 + reopen 120
constexpr uint32_t kWide = 300;            // ms, a pair caught by the torch stares wide
constexpr int32_t kBeamSpeed = 15;         // LEDs per second
constexpr int32_t kBeamHalf = 4 * 256 + 128;   // beam half width, 1/256 LED (about 8 LEDs lit)

const Rgb kColours[3] = {Rgb(255, 120, 0), Rgb(90, 255, 0), Rgb(255, 15, 0)};   // amber, toxic green, red

struct Pair {
    int32_t x;                 // left eye centre, 1/256 LED (LED i covers i*256 .. i*256+255)
    uint32_t t0, dur;          // current phase start and length (ms)
    uint32_t nextBlink, blinkT, nextLook, lookT, wideT;
    int16_t lookFrom, lookTo;  // pupil, -256 (one LED left) .. 256 (one LED right)
    uint8_t phase, sep, colour, w;   // w = eye width in LEDs (3, or 2 on a short strip)
    uint8_t blinks;            // blinks left in this hold
    uint8_t lid[2];            // torch shutter per eye, 0 shut .. 255 open
    uint8_t breath;            // breath phase
    bool fadeOut, blinking, twice, wide, caught;
};

struct State {
    Pair p[kMaxPairs];
    uint32_t beamT0, beamNext;
    int8_t beamDir;
    uint8_t sweeps;
    bool beamOn, slowPending;
};

// a blink at e ms: 3 LEDs -> 1 LED -> shut in 80 ms, shut 100 ms, open again in 120 ms
uint8_t blinkOpen(uint32_t e) {
    if (e < 80) return uint8_t(255 - e * 255 / 80);
    if (e < 180) return 0;
    if (e < kBlink) return uint8_t((e - 180) * 255 / 120);
    return 255;
}

int16_t lookAt(const Pair& q, uint32_t now) {
    const uint32_t e = now - q.lookT;
    if (e >= kLook) return q.lookTo;
    const uint8_t k = ease8InOutCubic(uint8_t(e * 255 / kLook));
    return int16_t(q.lookFrom + (q.lookTo - q.lookFrom) * k / 255);
}

void turn(Pair& q, uint32_t now, int16_t to, bool glide) {
    q.lookFrom = glide ? lookAt(q, now) : to;
    q.lookTo = to;
    q.lookT = now;
}

// footprint of a pair in whole LEDs, with a margin for the wide stare
int32_t leftEnd(const Pair& q) { return (q.x >> 8) - 3; }
int32_t rightEnd(const Pair& q) { return (q.x >> 8) + q.sep + 3; }

// a new spot, not overlapping other pairs and not under the torch; false = try again a bit later
bool place(Fx& fx, State& st, uint8_t k, uint32_t now) {
    Pair& q = st.p[k];
    q.w = fx.n < 60 ? 2 : 3;
    q.sep = uint8_t(q.w == 2 ? 4 : fx.rng->range(5, 7));        // 2-3 dark LEDs between the eyes
    const int32_t lo = 3, hi = int32_t(fx.n) - q.sep - 4;
    if (hi <= lo) return false;
    int32_t bx = 0;
    if (st.beamOn) bx = (st.beamDir > 0 ? -6 * 256 : (int32_t(fx.n) + 6) * 256) + st.beamDir * int32_t(now - st.beamT0) * kBeamSpeed * 256 / 1000;
    for (uint8_t t = 0; t < 10; ++t) {
        const int32_t i = fx.rng->range(lo, hi + 1);
        q.x = i * 256 + (q.w == 3 ? 128 : 0);
        bool ok = true;
        for (uint8_t j = 0; j < kMaxPairs && ok; ++j) {
            const Pair& o = st.p[j];
            if (j == k || o.phase == kGap) continue;
            if (leftEnd(q) <= rightEnd(o) + 2 && leftEnd(o) <= rightEnd(q) + 2) ok = false;
        }
        if (ok && st.beamOn && (leftEnd(q) * 256 < bx + 14 * 256 && rightEnd(q) * 256 > bx - 14 * 256)) ok = false;
        if (!ok) continue;
        q.colour = uint8_t(fx.rng->below(3));
        for (uint8_t j = 0; j < kMaxPairs; ++j)                     // prefer a colour no other pair shows
            if (j != k && st.p[j].phase != kGap && st.p[j].colour == q.colour) { q.colour = uint8_t(fx.rng->below(3)); break; }
        const int16_t first = q.w == 2 ? (fx.rng->u8() & 1 ? 256 : -256) : int16_t((fx.rng->below(3) - 1) * 256);
        turn(q, now, first, false);
        q.lid[0] = q.lid[1] = 255;
        q.breath = fx.rng->u8();
        q.blinking = q.twice = q.wide = q.caught = false;
        q.phase = kIn;
        q.t0 = now;
        return true;
    }
    return false;
}

void toGap(Fx& fx, Pair& q, uint32_t now) {
    q.phase = kGap;
    q.t0 = now;
    q.dur = uint32_t(fx.rng->range(1500, 4001));
    q.wide = q.caught = false;
}

// one eye: dim sides, a bright pupil; open 255..128 dims the sides away, 128..0 dims the pupil
void drawEye(Fx& fx, int32_t x, uint8_t w, int16_t look, Rgb c, uint8_t level, uint8_t open) {
    const uint8_t sideK = open >= 128 ? uint8_t(open - 128 >= 127 ? 255 : (open - 128) * 2) : 0;
    const uint8_t midK = open >= 128 ? 255 : uint8_t(open * 2);
    if (sideK) fun::span(fx, x - w * 128, x + w * 128, c.scaled(uint8_t(uint32_t(level) * 89 / 255 * sideK / 255)));
    const int32_t travel = (int32_t(w) - 1) * 128;
    if (midK) fun::blob(fx, x + travel * look / 256, 256, c.scaled(uint8_t(uint32_t(level) * midK / 255)));
}

}  // namespace

void fxEyesDark(Fx& fx) {
    const uint32_t now = fx.now;
    // the fog: two slow waves, 3..8 of 255, drifting between deep purple and deep green
    for (uint16_t i = 0; i < fx.n; ++i) {
        const uint8_t a = sin8(uint8_t(i * 7 + now / 40)), b = sin8(uint8_t(i * 3 - now / 63 + 90));
        const uint8_t lvl = uint8_t(3 + uint32_t(a) * b * 5 / 65025);
        const uint8_t mix = sin8(uint8_t(i * 2 + now / 90));
        fx.px[i] = Rgb(uint8_t(lvl * 6 / 10), 0, lvl).lerp(Rgb(0, lvl, uint8_t(lvl / 5)), mix);
    }
    State* st = fx.alloc<State>();
    if (!st || fx.n < 24) {                                         // too short for the story: one pair that blinks
        const uint32_t e = now % 3000;
        const uint8_t open = e >= 2700 ? blinkOpen(e - 2700) : 255;
        const Rgb c = kColours[0].scaled(uint8_t(scale8(open, beatsin8(30, 180, 240, now))));
        if (fx.n < 6) { fx.px[fx.n / 2] = c; return; }
        fx.px[fx.n / 2 - 2] = c;
        fx.px[fx.n / 2 + 1] = c;
        return;
    }
    if (fx.call == 0) {
        for (uint8_t k = 0; k < kMaxPairs; ++k) {
            st->p[k].phase = kGap;
            st->p[k].t0 = now;
            st->p[k].dur = 300 + k * uint32_t(fx.rng->range(900, 1800));   // pairs appear one after another
        }
        st->beamOn = false;
        st->beamNext = now + uint32_t(fx.rng->range(7000, 11000));
    }
    uint8_t want = uint8_t(1 + fx.intensity * 4 / 256);
    const uint8_t room = uint8_t(fx.n / 28 < 1 ? 1 : fx.n / 28);
    if (want > room) want = room;

    // the torch: starts off one end, sweeps to the other at 15 LEDs per second
    if (!st->beamOn && int32_t(now - st->beamNext) >= 0) {
        st->beamOn = true;
        st->beamT0 = now;
        st->beamDir = fx.rng->u8() & 1 ? 1 : -1;
        st->slowPending = ++st->sweeps % 3 == 0;                    // every 3rd sweep catches a slow pair
    }
    int32_t bx = 0;
    if (st->beamOn) {
        const int32_t start = st->beamDir > 0 ? -6 * 256 : (int32_t(fx.n) + 6) * 256;
        bx = start + st->beamDir * int32_t((now - st->beamT0) * kBeamSpeed * 256 / 1000);
        if (bx < -7 * 256 || bx > (int32_t(fx.n) + 7) * 256) {
            st->beamOn = false;
            st->beamNext = now + uint32_t(fx.rng->range(5000, 12000));
        }
    }
    if (st->beamOn) {                                               // soft-edged warm-white beam, under the eyes
        for (int32_t i = (bx - kBeamHalf) >> 8; i <= (bx + kBeamHalf) >> 8; ++i) {
            if (i < 0 || i >= fx.n) continue;
            const int32_t d = i * 256 + 128 - bx, ad = d < 0 ? -d : d;
            if (ad >= kBeamHalf) continue;
            const uint8_t k = ease8InOutQuad(uint8_t(255 - ad * 255 / kBeamHalf));
            fx.px[i].add(Rgb(255, 185, 110).scaled(uint8_t(uint32_t(k) * 150 / 255)));
        }
    }

    for (uint8_t k = 0; k < kMaxPairs; ++k) {
        Pair& q = st->p[k];
        const uint32_t e = now - q.t0;
        if (q.phase == kGap) {
            if (k < want && e >= q.dur && !place(fx, *st, k, now)) q.dur = e + 300;
            if (q.phase == kGap) continue;
        }
        uint8_t level = 255;                                        // fade in / out
        uint8_t open = 255;
        if (q.phase == kIn) {
            if (e < kFadeIn) { const uint32_t u = e * 255 / kFadeIn; level = uint8_t(u * u / 255); }
            else {
                q.phase = kHold;
                q.t0 = now;
                q.dur = uint32_t(fx.rng->range(3000, 8001));
                q.blinks = uint8_t(fx.rng->range(1, 3));
                q.nextBlink = now + uint32_t(fx.rng->range(600, int32_t(q.dur / 2)));   // the first one always fits
                q.nextLook = now + uint32_t(fx.rng->range(1500, 3001));
            }
        }
        if (q.phase == kHold) {
            if (q.wide) {                                           // caught: stares wide, then snaps shut
                if (now - q.wideT >= kWide) { q.phase = kOut; q.t0 = now; q.dur = 120; q.fadeOut = false; q.wide = false; }
            } else {
                if (!q.blinking && (q.blinks > 0 || q.twice) && int32_t(now - q.nextBlink) >= 0) {
                    q.blinking = true;
                    q.blinkT = now;
                    if (q.twice) q.twice = false;
                    else { --q.blinks; q.twice = fx.rng->u8() < 70; }   // about one blink in four is double
                }
                if (q.blinking) {
                    open = blinkOpen(now - q.blinkT);
                    if (now - q.blinkT >= kBlink) {
                        q.blinking = false;
                        q.nextBlink = now + (q.twice ? 250 : uint32_t(fx.rng->range(1200, 3001)));
                    }
                }
                if (!q.blinking && int32_t(now - q.nextLook) >= 0) {   // looks somewhere else
                    const int16_t cur = q.lookTo;
                    int16_t to;
                    if (q.w == 2) to = int16_t(-cur);
                    else if (cur != 0) to = fx.rng->u8() < 160 ? 0 : int16_t(-cur);
                    else to = fx.rng->u8() & 1 ? 256 : -256;
                    turn(q, now, to, true);
                    q.nextLook = now + uint32_t(fx.rng->range(1500, 3001));
                }
                if (now - q.t0 >= q.dur && !q.blinking && !q.twice) {   // time to go
                    q.phase = kOut;
                    q.t0 = now;
                    q.fadeOut = fx.rng->u8() & 1;
                    q.dur = q.fadeOut ? 900 : 300;
                }
            }
        }
        if (q.phase == kOut) {
            const uint32_t eo = now - q.t0;
            if (eo >= q.dur) { toGap(fx, q, now); continue; }
            const uint8_t u = uint8_t(255 - eo * 255 / q.dur);
            if (q.fadeOut) level = uint8_t(uint32_t(u) * u / 255);
            else open = u;                                          // a last slow blink that does not reopen
        }

        // the torch: each eye shuts ~3 LEDs before the beam reaches it, opens again after it passed
        const int32_t xs[2] = {q.x, q.x + q.sep * 256};
        for (uint8_t s = 0; s < 2; ++s) {
            bool shut = false, passed = false;
            if (st->beamOn) {
                const int32_t ahead = (xs[s] - bx) * st->beamDir;   // > 0: the beam is still coming
                shut = ahead < kBeamHalf + 3 * 256 && ahead > -(kBeamHalf + 2 * 256);
                passed = ahead <= 0;
            }
            if (shut && !q.caught && st->slowPending && q.phase == kHold && !q.wide) {   // this pair is too slow
                st->slowPending = false;
                q.wide = q.caught = true;
                q.wideT = now;
                q.blinking = q.twice = false;
                turn(q, now, 0, true);
            }
            if (q.wide || q.caught) continue;
            const uint8_t stepClose = uint8_t(fx.dt * 255 / 70 > 255 ? 255 : fx.dt * 255 / 70);
            const uint8_t stepOpen = uint8_t(fx.dt * 255 / 120 > 255 ? 255 : fx.dt * 255 / 120);
            q.lid[s] = uint8_t(fun::approach(q.lid[s], shut ? 0 : 255, shut ? stepClose : stepOpen));
            if (shut && passed && q.lid[s] < 40) {                  // behind closed lids, turn after the light
                turn(q, now, int16_t(st->beamDir * 256), false);
                q.nextLook = now + uint32_t(fx.rng->range(1500, 3001));
            }
        }

        // breath: about +-15 % at 0.5 Hz; the wide stare is 20 % brighter
        const uint8_t breath = uint8_t(183 + uint32_t(sin8(uint8_t(now * 128 / 1000 + q.breath))) * 64 / 255);
        const uint8_t lvl = q.wide ? 255 : scale8(breath, level);
        const int16_t look = lookAt(q, now);
        for (uint8_t s = 0; s < 2; ++s) {
            const uint8_t o = q.wide ? 255 : (open < q.lid[s] ? open : q.lid[s]);
            drawEye(fx, xs[s], q.wide ? 5 : q.w, q.wide ? 0 : look, kColours[q.colour], lvl, o);
        }
    }
}
