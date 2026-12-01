// Wanderers — one palette colour fills the garland; 2-3 big soft waves of other palette colours
// (each 1/8 .. 1/4 of the garland) walk around on it. Each walk: pick a direction, a distance and
// a pace, speed up gently, slow down, stop for a moment, then walk again. Where waves meet, their
// colours mix (idea: chat 2026-12-01). Speed = pace. Effect = wave size.
//   Wanderers         paint mixing: overlapping waves blend into an in-between colour
//   Wanderers Glow    light mixing: overlapping waves add up (red + green = yellow), brighter where they cross
//   Wanderers Seasons paint mixing; at every stop a wave may take a new colour, and now and then the
//                     background slowly turns into another palette colour
#include "fx/fx.h"

using namespace m8;

namespace {

enum : uint8_t { kPaint, kGlow, kSeasons };

struct Walker {
    int32_t from, to;     // centre at walk start / end, 1/256 LED
    uint32_t start;       // walk start (fx.now)
    uint16_t dur;         // walk length, ms (0 = standing)
    uint16_t rest;        // pause after the walk, ms
    uint8_t col, prevCol; // clean colour index; Seasons fades from prevCol
    uint32_t colAt;       // when col was taken
};

struct State {
    Walker w[3];
    uint8_t bg, prevBg;
    uint32_t bgAt, nextBg;
};

uint8_t pickOther(Fx& fx, uint8_t avoidA, uint8_t avoidB) {
    const uint8_t nc = fx.pal->cleanCount();
    if (nc <= 1) return 0;
    for (uint8_t tries = 0; tries < 8; ++tries) {
        const uint8_t c = uint8_t(fx.rnd(nc));
        if (c != avoidA && (nc <= 2 || c != avoidB)) return c;
    }
    return uint8_t((avoidA + 1) % nc);
}

int32_t centre(const Walker& k, uint32_t now) {
    if (int32_t(now - k.start) < 0) return k.from;
    if (!k.dur || now - k.start >= k.dur) return k.to;
    const uint8_t f = ease8InOutCubic(uint8_t((now - k.start) * 255u / k.dur));
    return k.from + (k.to - k.from) * f / 255;
}

// a new walk from where it stands: direction, distance (10-50 % of the garland) and pace
void newWalk(Fx& fx, Walker& k, uint32_t now) {
    const int32_t n = int32_t(fx.n) * 256, here = k.to;
    int32_t dist = fx.rng->range(n / 10, n / 2);
    bool right = fx.rng->u8() & 1;
    if ((right ? n - here : here) < n / 10) right = !right;   // too close to that end: turn round
    const int32_t room = right ? n - here : here;
    if (dist > room) dist = room;
    k.from = here;
    k.to = right ? here + dist : here - dist;
    const int32_t pace = fx.rng->range(6 * 256, 16 * 256);    // average LEDs per second, 1/256
    k.dur = uint16_t(dist * 1000 / pace < 400 ? 400 : (dist * 1000 / pace > 12000 ? 12000 : dist * 1000 / pace));
    k.rest = uint16_t(fx.rng->range(300, 2500));
    k.start = now;
}

Rgb fade(const Fx& fx, uint8_t a, uint8_t b, uint32_t since) {   // 3 s colour change a → b
    if (since >= 3000) return fx.pal->clean(b);
    return fx.pal->clean(a).lerp(fx.pal->clean(b), uint8_t(since * 255u / 3000u));
}

void wander(Fx& fx, uint8_t mode) {
    State* s = fx.alloc<State>();
    if (!s) { for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = fx.pal->clean(0); return; }
    const uint8_t count = fx.n < 60 ? 2 : 3;
    const uint32_t now = fx.now;
    const uint16_t half = uint16_t(fx.n * (16u + fx.intensity * 16u / 255u) / 256u + 1);   // 1/16 .. 1/8 of the strip = waves 1/8 .. 1/4 wide
    if (fx.call == 0) {
        s->bg = s->prevBg = uint8_t(fx.rnd(fx.pal->cleanCount()));
        s->bgAt = 0; s->nextBg = now + fx.rng->range(20000, 40000);
        for (uint8_t j = 0; j < count; ++j) {
            Walker& k = s->w[j];
            k.to = int32_t((uint32_t(fx.n) * (2 * j + 1) / (2 * count)) * 256);
            k.col = k.prevCol = pickOther(fx, s->bg, j ? s->w[j - 1].col : 0xFF);
            k.colAt = 0;
            newWalk(fx, k, now + j * 700);
        }
    }

    if (mode == kSeasons && int32_t(now - s->nextBg) >= 0) {
        s->prevBg = s->bg; s->bg = pickOther(fx, s->bg, 0xFF); s->bgAt = now;
        s->nextBg = now + fx.rng->range(25000, 45000);
    }
    for (uint8_t j = 0; j < count; ++j) {
        Walker& k = s->w[j];
        if (int32_t(now - k.start) >= 0 && now - k.start >= uint32_t(k.dur) + k.rest) {
            newWalk(fx, k, now);
            if (mode == kSeasons && fx.rng->u8() < 90) { k.prevCol = k.col; k.col = pickOther(fx, s->bg, k.col); k.colAt = now; }
        }
    }

    const Rgb bg = mode == kSeasons ? fade(fx, s->prevBg, s->bg, now - s->bgAt) : fx.pal->clean(s->bg);
    int32_t c[3];
    Rgb col[3];
    for (uint8_t j = 0; j < count; ++j) {
        c[j] = centre(s->w[j], now);
        col[j] = mode == kSeasons ? fade(fx, s->w[j].prevCol, s->w[j].col, now - s->w[j].colAt) : fx.pal->clean(s->w[j].col);
    }
    const int32_t hq = int32_t(half) * 256;
    for (uint16_t i = 0; i < fx.n; ++i) {
        uint16_t wt[3], total = 0, top = 0;
        for (uint8_t j = 0; j < count; ++j) {
            int32_t d = int32_t(i) * 256 + 128 - c[j];
            if (d < 0) d = -d;
            wt[j] = d >= hq ? 0 : ease8InOutCubic(uint8_t(255 - d * 255 / hq));
            total += wt[j];
            if (wt[j] > top) top = wt[j];
        }
        if (!total) { fx.px[i] = bg; continue; }
        if (mode == kGlow) {          // light: background dims under the waves, the waves add up
            Rgb p = bg.scaled(uint8_t(255 - (total > 255 ? 255 : total)));
            for (uint8_t j = 0; j < count; ++j) if (wt[j]) p.add(col[j].scaled(uint8_t(wt[j])));
            fx.px[i] = p;
        } else {                      // paint: weighted average of the wave colours over the background
            uint32_t r = 0, g = 0, b = 0;
            for (uint8_t j = 0; j < count; ++j) { r += col[j].r * wt[j]; g += col[j].g * wt[j]; b += col[j].b * wt[j]; }
            const Rgb mix(uint8_t(r / total), uint8_t(g / total), uint8_t(b / total));
            fx.px[i] = bg.lerp(mix, uint8_t(total > 255 ? 255 : total));
        }
    }
}

}  // namespace

void fxWanderers(Fx& fx) { wander(fx, kPaint); }
void fxWanderersGlow(Fx& fx) { wander(fx, kGlow); }
void fxWanderersSeasons(Fx& fx) { wander(fx, kSeasons); }
