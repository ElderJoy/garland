// Sleepy Face 2 (redesign of Sleepy Face, owner-approved 2026-12-03). A black strip; somewhere in the middle a face
// sleeps on a soft "pillow": a dim glow in the palette colour, only about 12 LEDs to each side, that breathes slowly
// (one breath every ~6 s). The face is two closed eyes, short warm lines 3 LEDs long, a few LEDs apart. On every breath
// out a small blue Z leaves the face: a 1-LED dot that rises away along the strip for ~25 LEDs, growing to 3 LEDs and
// fading. Now and then the sleeper snores: the pillow swells a little for a moment.
// Every 40-90 s the sun comes up: an amber ray (6 LEDs, soft edges) crawls in from the far end, slowing as it nears
// the face, and warms the pillow. When it touches the face the eye on its side opens (wider, brighter, a blue pupil)
// and looks at it; then both eyes open wide and stare. The ray gives up and slides back out; the eyes follow it, then
// close slowly with one drowsy flutter, and one BIG Z (5 LEDs) floats away. Every wake-up differs a little (ray speed,
// how long each look lasts).
// Speed = how fast everything happens. Effect = wake-ups: how often the sun comes.
#include "fx/fx.h"
#include "fx/fun.h"

using namespace m8;

namespace {

constexpr uint32_t kBreathMs = 6000;        // one breath
constexpr int32_t kPillow = 12 * 256;       // pillow glow reach to each side, 1/256 LED
constexpr int32_t kEyeOff = 7 * 128;        // eye centre from the face centre (centres 7 LEDs apart: 3 + 4 gap)
constexpr int32_t kRayHalf = 3 * 256;       // the ray is 6 LEDs long
const Rgb kLid = Rgb(255, 150, 60).scaled(42);   // a closed eye: a dim warm line
const Rgb kWhite = Rgb(170, 125, 80);             // an open eye
const Rgb kPupil = Rgb(10, 45, 170);
const Rgb kZ = Rgb(110, 120, 200);
const Rgb kRay = Rgb(255, 130, 20);

struct Z {                   // one Z floating away from the face
    uint32_t t0;
    int32_t x0;              // start, 1/256 LED
    uint16_t dur;            // ms
    uint8_t dist, w0, w1, peak;   // LEDs travelled, start / end width (LEDs x 32), top brightness
    bool on;
};

struct State {
    uint32_t wakeAt, snoreAt, ev0;   // next wake-up, next snore, current wake-up start (ms)
    int32_t face;            // face centre, 1/256 LED
    int32_t rayFrom, rayStop;     // ray centre: off-strip start, where it touches the face
    uint16_t tIn, hold1, hold2, tOut, tClose;   // wake-up timeline pieces, ms
    int8_t side;             // +1: the far end (the sun) is at the high end of the strip; Z's float the other way
    uint8_t lastPhase;
    bool ready, event, bigZ;
    Z z[3];
};

uint32_t wakeGap(Fx& fx) { return uint32_t(fx.rng->range(40000, 90001)) * (384u - fx.intensity) / 256u; }

// smoothstep on 0..256 -> 0..256
int32_t smooth(int32_t w) { return w <= 0 ? 0 : w >= 256 ? 256 : w * w * (768 - 2 * w) / 65536; }
// 0..256 eased: out = fast start, slow end; in = slow start
int32_t easeOut(int32_t u) { return 256 - (256 - u) * (256 - u) / 256; }
int32_t easeIn(int32_t u) { return u * u / 256; }
// progress of now through [a, a + len) as 0..256
int32_t prog(uint32_t e, uint32_t a, uint32_t len) { return e <= a ? 0 : e >= a + len ? 256 : int32_t((e - a) * 256u / len); }

// light added around c: full inside +-core, soft edge of the given length (all 1/256 LED)
void glow(Fx& fx, int32_t c, int32_t core, int32_t edge, Rgb col) {
    const int32_t lo = (c - core - edge) >> 8, hi = (c + core + edge) >> 8;
    for (int32_t i = lo < 0 ? 0 : lo; i <= hi && i < int32_t(fx.n); ++i) {
        int32_t d = i * 256 + 128 - c;
        if (d < 0) d = -d;
        const int32_t w = d <= core ? 256 : smooth(256 - (d - core) * 256 / edge);
        if (w > 0) fx.px[i].add(col.scaled(uint8_t(w > 255 ? 255 : w)));
    }
}

// an eye: shut = 3-LED dim warm line; opening = wider (up to 5 LEDs), brighter, then a pupil looking along look
void drawEye(Fx& fx, int32_t x, uint8_t open, int16_t look) {
    const int32_t hw = (3 * 256 + 2 * 256 * open / 255) / 2;
    const Rgb col = kLid.lerp(kWhite, open);
    fun::span(fx, x - hw, x + hw, col);
    if (open <= 120) return;
    const int32_t travel = hw - 128 - 64;
    const int32_t pc = x + travel * look / 256;
    fun::span(fx, pc - 128, pc + 128, col.lerp(kPupil, uint8_t((open - 120) * 255 / 135)));
}

void emitZ(State& st, uint32_t now, uint16_t dur, uint8_t dist, uint8_t w0, uint8_t w1, uint8_t peak) {
    for (Z& z : st.z)
        if (!z.on) {
            z = {now, st.face - st.side * (kEyeOff + 3 * 256), dur, dist, w0, w1, peak, true};
            return;
        }
}

// plan the next wake-up: ray speed and how long each look lasts
void planWake(Fx& fx, State& st, uint32_t now) {
    st.ev0 = now;
    st.event = true;
    st.bigZ = false;
    st.rayFrom = st.side > 0 ? (int32_t(fx.n) + 4) * 256 : -4 * 256;
    st.rayStop = st.face + st.side * (kEyeOff + 3 * 256 + kRayHalf);
    const int32_t d = (st.rayFrom > st.rayStop ? st.rayFrom - st.rayStop : st.rayStop - st.rayFrom) >> 8;
    st.tIn = uint16_t(uint32_t(d) * 1000u / uint32_t(fx.rng->range(7, 11)));    // crawls at 7-10 LEDs/s
    st.hold1 = uint16_t(fx.rng->range(900, 1900));
    st.hold2 = uint16_t(fx.rng->range(1200, 2400));
    st.tOut = uint16_t(fx.rng->range(4500, 6000));
    st.tClose = uint16_t(fx.rng->range(2600, 3600));
}

}  // namespace

void fxSleepyFace2(Fx& fx) {
    for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = Rgb(0, 0, 0);
    State* st = fx.alloc<State>();
    const uint32_t now = fx.now;
    const uint8_t phase = uint8_t((now % kBreathMs) * 256u / kBreathMs);
    const uint8_t breath = sin8(uint8_t(phase - 64));             // 0 at the start of a breath in, top halfway
    const Rgb pillow = fx.color(150).maxBright();
    if (!st || fx.n < 24) {                                        // too short for a face: a breathing pillow, closed eyes
        for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = pillow.scaled(uint8_t(30 + scale8(breath, 50)));
        if (fx.n >= 9) for (int8_t k = -1; k <= 1; k += 2) fx.px[fx.n / 2 + k * 2] = kLid.scaled(255);
        return;
    }
    if (!st->ready) {
        st->ready = true;
        st->side = fx.rng->coin() ? 1 : -1;                        // face nearer one end, the sun comes from the other
        st->face = int32_t(fx.n) * fx.rng->range(32, 44) / 100 * 256;
        if (st->side < 0) st->face = (int32_t(fx.n) - 1) * 256 - st->face;
        st->wakeAt = now + uint32_t(fx.rng->range(12000, 20000));  // the first one comes soon
        st->snoreAt = now + uint32_t(fx.rng->range(15000, 40000));
        st->lastPhase = phase;
    }

    // ---- the wake-up timeline (ms since it started) ----
    uint8_t open[2] = {0, 0};                                      // [0] = the eye on the sun's side
    int16_t look = 0;
    int32_t rayC = 0, near = 0;                                    // ray centre; how near the ray is (0..256)
    bool ray = false, asleep = true;
    if (!st->event && int32_t(now - st->wakeAt) >= 0) planWake(fx, *st, now);
    if (st->event) {
        const uint32_t e = now - st->ev0;
        const uint32_t a = st->tIn, b = a + 800, c = b + st->hold1, d = c + 700, f = d + st->hold2;
        const uint32_t g = f + st->tOut, h = g + st->tClose;
        fx.busy = e < h + 2000;
        asleep = e + 1500 < a || e > h + 300;                      // holds its breath while the sun is close
        if (e < g) {                                               // in, wait, out
            ray = true;
            const int32_t span = st->rayStop - st->rayFrom;
            const int32_t u = e < a ? easeOut(prog(e, 0, a)) : e < f ? 256 : 256 - easeIn(prog(e, f, st->tOut));
            rayC = st->rayFrom + int32_t(int64_t(span) * u / 256);
            near = smooth(256 - ((rayC - st->rayStop) * st->side) / 30);         // warms the pillow within ~30 LEDs
        }
        // one eye opens and looks at the sun, then both open wide; they follow it out, then close with a flutter
        int32_t o0 = 0, o1 = 0;
        if (e >= a && e < c) o0 = 200 * smooth(prog(e, a, 800)) / 256;
        else if (e >= c && e < g) { o0 = 200 + 55 * smooth(prog(e, c, 700)) / 256; o1 = 255 * smooth(prog(e, c, 700)) / 256; }
        if (e >= f && e < g) { const int32_t k = 255 - 70 * prog(e, f, st->tOut) / 256; o0 = o0 < k ? o0 : k; o1 = o1 < k ? o1 : k; }
        if (e >= g && e < h) {                                     // 185 -> 40, back up to 90, then shut
            const int32_t p = prog(e, g, st->tClose);
            const int32_t v = p < 110 ? 185 - 145 * smooth(p * 256 / 110) / 256
                            : p < 150 ? 40 + 50 * smooth((p - 110) * 256 / 40) / 256
                            : 90 - 90 * smooth((p - 150) * 256 / 106) / 256;
            o0 = o1 = v;
        }
        open[0] = uint8_t(o0);
        open[1] = uint8_t(o1);
        const int32_t lk = e < a ? 0 : e < f ? 220 * smooth(prog(e, a + 200, 600)) / 256
                                 : e < g ? 220 + 36 * prog(e, f, st->tOut) / 256 : 256 - 256 * smooth(prog(e, g, 1200)) / 256;
        look = int16_t(lk * st->side);
        if (!st->bigZ && e >= h + 300) {                           // and one big Z goes out
            st->bigZ = true;
            emitZ(*st, now, 6000, 36, 64, 160, 235);
        }
        if (e >= h + 6500) {
            st->event = false;
            fx.busy = false;
            st->wakeAt = now + wakeGap(fx);
        }
    }

    // ---- pillow: breathes, swells for a snore, warms when the sun is near ----
    int32_t bri = 22 + breath * 30 / 255;
    const uint32_t sn = now - st->snoreAt;
    if (int32_t(sn) >= 0) {
        if (sn < 300) bri += 26 * sin8(uint8_t(sn * 128u / 300u)) / 255;   // a short soft swell
        else st->snoreAt = now + uint32_t(fx.rng->range(20000, 50000));
    }
    if (!asleep) st->snoreAt = now + 5000;                         // no snoring while awake
    const Rgb pc = pillow.lerp(Rgb(255, 150, 60), uint8_t(near * 160 / 256));
    glow(fx, st->face, 3 * 256, kPillow, pc.scaled(uint8_t(bri)));
    for (int32_t i = (st->face >> 8) - 6; i <= (st->face >> 8) + 6; ++i) {   // the head is darker: the eyes stand out
        if (i < 0 || i >= int32_t(fx.n)) continue;
        int32_t d = i * 256 + 128 - st->face;
        d = d < 0 ? -d : d;
        fx.px[i] = fx.px[i].scaled(uint8_t(d >= 6 * 256 ? 255 : 90 + 165 * d / (6 * 256)));
    }

    // ---- Z's: one per breath out while asleep ----
    if (asleep && st->lastPhase < 128 && phase >= 128) emitZ(*st, now, 4000, 25, 32, 96, 200);
    st->lastPhase = phase;
    for (Z& z : st->z) {
        if (!z.on) continue;
        const uint32_t t = now - z.t0;
        if (t >= z.dur) { z.on = false; continue; }
        const int32_t u = int32_t(t * 256u / z.dur);
        const int32_t x = z.x0 - st->side * int32_t(z.dist) * easeOut(u);
        const int32_t w = (z.w0 + (z.w1 - z.w0) * u / 256) * 8;   // full width, 1/256 LED
        const int32_t k = t < 400 ? int32_t(t) * 256 / 400 : 256 - (u - 26) * 256 / 230;
        glow(fx, x, w / 2 > 128 ? w / 2 - 128 : 0, 256, kZ.scaled(uint8_t(z.peak * (k < 0 ? 0 : k) / 256)));
    }

    // ---- the sun ray ----
    if (ray) glow(fx, rayC, kRayHalf - 256, 256, kRay.scaled(150));

    // ---- the eyes ----
    drawEye(fx, st->face + st->side * kEyeOff, open[0], look);
    drawEye(fx, st->face - st->side * kEyeOff, open[1], look);
}
