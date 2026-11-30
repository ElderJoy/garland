// Sound-reactive effects: they read fx.audio (WLED Audio Sync data from another device).
// Without a sender (fx.audio null or not active) each one plays a calm idle look instead of black.
// Intensity = sensitivity: 128 = as sent, 255 ≈ 1.8×, 0 ≈ 0.2×.
#include "fx/fx.h"

using namespace m8;

namespace {

const AudioFrame kSilence;

const AudioFrame& sound(const Fx& fx) { return fx.audio && fx.audio->active ? *fx.audio : kSilence; }
bool hearing(const Fx& fx) { return fx.audio && fx.audio->active; }

uint8_t gain(const Fx& fx, uint8_t v) {
    const uint32_t g = uint32_t(v) * (fx.intensity + 32u) / 160u;
    return g > 255 ? 255 : uint8_t(g);
}

// a new beat since the last frame (each packet counts once)
bool newBeat(Fx& fx, const AudioFrame& a) {
    const uint16_t s = uint16_t(a.seq);
    if (s == fx.aux1) return false;
    fx.aux1 = s;
    return a.peak;
}

Rgb maxOf(const Rgb& a, const Rgb& b) {
    return Rgb(a.r > b.r ? a.r : b.r, a.g > b.g ? a.g : b.g, a.b > b.b ? a.b : b.b);
}

}  // namespace

// VU meter from the centre: the bar grows both ways with the volume, palette runs centre → ends,
// a peak dot holds for a moment and falls back. Idle: the bar breathes slowly.
void fxVuMeter(Fx& fx) {
    struct St { uint16_t lvl; uint16_t peak; uint16_t hold; };
    St* s = fx.alloc<St>();
    const uint16_t half = uint16_t((fx.n + 1) / 2);
    if (!s || half == 0) { fill(fx.px, fx.n, fx.color(0)); return; }
    const uint8_t v = hearing(fx) ? gain(fx, sound(fx).vol) : uint8_t(16 + scale8(sin8(uint8_t(fx.now / 24)), 48));
    const uint16_t target = uint16_t(uint32_t(v) * half * 16u / 255u);   // ×16 fixed point
    if (target > s->lvl) s->lvl = uint16_t(s->lvl + (target - s->lvl + 1) / 2);   // rises fast
    else s->lvl = uint16_t(s->lvl - (s->lvl - target + 7) / 8);                   // falls slowly
    const uint16_t len = uint16_t(s->lvl >> 4);
    if (len >= s->peak) { s->peak = len; s->hold = 15; }
    else if (s->hold) --s->hold;
    else if (fx.call % 3 == 0 && s->peak) --s->peak;
    fadeToBlackBy(fx.px, fx.n, 96);
    const uint16_t mid = uint16_t(fx.n / 2);
    fx.px[mid] = maxOf(fx.px[mid], fx.color(0).scaled(qadd8(v, 24)));   // the centre always glows a little
    for (uint16_t d = 0; d < len && d < half; ++d) {
        const Rgb c = fx.color(uint8_t(uint32_t(d) * 255u / half));
        if (mid + d < fx.n) fx.px[mid + d] = c;
        if (d <= mid) fx.px[mid - d] = c;
    }
    if (s->peak && s->peak < half) {
        const Rgb c = fx.color(uint8_t(uint32_t(s->peak) * 255u / half)).lerp(Rgb(255, 255, 255), 128);
        if (mid + s->peak < fx.n) fx.px[mid + s->peak] = c;
        if (s->peak <= mid) fx.px[mid - s->peak] = c;
    }
}

// Spectrum: the strip is split into 16 parts, bass at the start, treble at the end; each part
// lights in its palette colour as loud as its band, and falls back smoothly. Idle: slow waves.
void fxSpectrum(Fx& fx) {
    uint8_t* lv = fx.alloc<uint8_t>(16);
    if (!lv) { fill(fx.px, fx.n, fx.color(0)); return; }
    const AudioFrame& a = sound(fx);
    const bool live = hearing(fx);
    for (uint8_t b = 0; b < 16; ++b) {
        const uint8_t v = live ? gain(fx, a.bands[b]) : uint8_t(10 + scale8(sin8(uint8_t(fx.now / 30 + b * 24)), 50));
        lv[b] = v > lv[b] ? v : qsub8(lv[b], 6);
    }
    for (uint16_t i = 0; i < fx.n; ++i) {
        const uint8_t b = uint8_t(uint32_t(i) * 16u / fx.n);
        fx.px[i] = fx.color(uint8_t(b * 16 + 8)).scaled(lv[b]);
    }
}

// Beat ripple: every beat throws a ring from a random spot that spreads and fades; the
// background glows softly with the volume. Idle: a slow ring every few seconds.
void fxBeatRipple(Fx& fx) {
    struct Ring { uint16_t pos; uint8_t age; uint8_t hue; };
    constexpr uint8_t kRings = 8, kLife = 40;   // frames
    Ring* r = fx.alloc<Ring>(kRings);
    if (!r) { fill(fx.px, fx.n, fx.color(0)); return; }
    if (fx.call == 0) for (uint8_t k = 0; k < kRings; ++k) r[k].age = kLife;
    const AudioFrame& a = sound(fx);
    bool spawn = newBeat(fx, a);
    if (!hearing(fx)) {
        if (fx.now - fx.step > 2600) { spawn = true; fx.step = fx.now; }
    } else if (!spawn && a.volRaw && gain(fx, a.volRaw) > 230 && fx.rnd(8) == 0) {
        spawn = true;   // loud passage without a beat flag: an extra ring now and then
    }
    if (spawn)
        for (uint8_t k = 0; k < kRings; ++k)
            if (r[k].age >= kLife) { r[k] = Ring{uint16_t(fx.rnd(fx.n)), 0, uint8_t(fx.rnd(256))}; break; }
    fadeToBlackBy(fx.px, fx.n, 40);
    const uint8_t bg = hearing(fx) ? uint8_t(gain(fx, a.vol) / 5) : 0;
    if (bg)
        for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = maxOf(fx.px[i], fx.color(uint8_t(i * 256u / fx.n)).scaled(bg));
    for (uint8_t k = 0; k < kRings; ++k) {
        Ring& g = r[k];
        if (g.age >= kLife) continue;
        const uint16_t rad = uint16_t(g.age * (fx.n < 60 ? 1 : fx.n / 60 + 1) / 2);
        const Rgb c = fx.color(g.hue).scaled(uint8_t(255 - g.age * 255 / kLife));
        const Rgb h = c.scaled(110);   // a softer LED on each side makes the ring 3 LEDs wide
        for (int8_t d = -1; d <= 1; ++d) {
            const Rgb& cc = d ? h : c;
            const int32_t o = int32_t(g.pos) + rad + d, i = int32_t(g.pos) - rad + d;
            if (o >= 0 && o < fx.n) fx.px[o] = maxOf(fx.px[o], cc);
            if (i >= 0 && i < fx.n && rad) fx.px[i] = maxOf(fx.px[i], cc);
        }
        ++g.age;
    }
}

// Bass & sparkle: the whole strip pulses with the bass in drifting palette colours, and the
// treble throws white sparks. Idle: a slow breathing glow with a rare spark.
void fxBassSparkle(Fx& fx) {
    const AudioFrame& a = sound(fx);
    uint8_t bass, treble;
    if (hearing(fx)) {
        bass = a.bands[0] > a.bands[1] ? a.bands[0] : a.bands[1];
        bass = gain(fx, bass > a.bands[2] ? bass : a.bands[2]);
        uint16_t t = 0;
        for (uint8_t b = 10; b < 16; ++b) t += a.bands[b];
        treble = gain(fx, uint8_t(t / 6));
    } else {
        bass = uint8_t(40 + scale8(sin8(uint8_t(fx.now / 40)), 60));
        treble = 20;
    }
    if (bass > fx.aux0) fx.aux0 = bass;
    else fx.aux0 = qsub8(uint8_t(fx.aux0), 8);
    const uint8_t lvl = uint8_t(24 + scale8(uint8_t(fx.aux0), 231));
    fadeToBlackBy(fx.px, fx.n, 80);
    const uint8_t shift = uint8_t(fx.now / 64);
    for (uint16_t i = 0; i < fx.n; ++i)
        fx.px[i] = maxOf(fx.px[i], fx.color(uint8_t(i * 256u / fx.n + shift)).scaled(lvl));
    const uint16_t sparks = uint16_t((uint32_t(treble) * treble / 255u) * fx.n / 2048u);
    for (uint16_t k = 0; k < sparks || (k == 0 && fx.rnd(300) < treble); ++k) fx.px[fx.rnd(fx.n)] = Rgb(255, 255, 255);
}
