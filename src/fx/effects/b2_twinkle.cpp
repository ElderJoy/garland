// Batch 2, twinkles: Twinkleup, Twinklecat, Snow Sparkle, Fairy.
#include "fx/fx.h"

namespace {

// FastLED random8/random16 sequence, re-seeded every frame so per-pixel "random" values are stable
struct Lcg16 {
    uint16_t s;
    uint16_t next16() { s = uint16_t(s * 2053u + 13849u); return s; }
    uint8_t next8() { const uint16_t r = next16(); return uint8_t(uint8_t(r) + uint8_t(r >> 8)); }
};

inline uint16_t prng16(uint16_t x) { return uint16_t(x * 2053u + 1384u); }

}  // namespace

// From WLED v0.14.4 mode_twinkleup (Andrew Tuline, MIT). Intensity = share of pixels that twinkle.
void fxTwinkleup(Fx& fx) {
    Lcg16 r{535};
    const uint32_t t = fx.now;
    for (uint16_t i = 0; i < fx.n; ++i) {
        const uint8_t start = r.next8();
        uint8_t bri = m8::sin8(uint8_t(start + (t >> 3)));        // WLED speed 128: 16*now/128
        if (r.next8() > fx.intensity) bri = 0;
        fx.px[i] = fx.color(uint8_t(r.next8() + t / 100)).scaled(bri);
    }
}

// From WLED v0.14.4 mode_twinklecat = twinklefox_base(cat) (Mark Kriegsman, MIT): instant on, slow
// fade with incandescent cooling. Intensity = twinkle density (1..8 of 8).
void fxTwinklecat(Fx& fx) {
    const uint8_t density = uint8_t((fx.intensity >> 5) + 1);
    const uint16_t div = 18;                                     // WLED speed 128: 3 + (127 >> 3)
    uint16_t prng = 11337;
    for (uint16_t i = 0; i < fx.n; ++i) {
        prng = prng16(prng);
        const uint16_t offset = prng;
        prng = prng16(prng);
        const uint8_t mult = uint8_t(((((prng & 0xFF) >> 4) + (prng & 0x0F)) & 0x0F) + 0x08);
        const uint32_t clock = uint32_t((uint64_t(fx.now) * mult) >> 3) + offset;
        const uint8_t salt = uint8_t(prng >> 8);

        const uint16_t ticks = uint16_t(clock / div);
        const uint8_t fast = uint8_t(ticks);
        uint16_t slow = uint16_t((ticks >> 8) + salt);
        slow = uint16_t(slow + m8::sin8(uint8_t(slow)));
        slow = prng16(slow);
        const uint8_t slow8 = uint8_t((slow & 0xFF) + (slow >> 8));

        Rgb c;
        if (((slow8 & 0x0E) / 2) < density) {
            const uint8_t bright = uint8_t(255 - fast);
            c = fx.color(uint8_t(slow8 - salt)).scaled(bright);
            if (fast >= 128) {
                const uint8_t cool = uint8_t((fast - 128) >> 4);
                c.g = m8::qsub8(c.g, cool);
                c.b = m8::qsub8(c.b, uint8_t(cool * 2));
            }
        }
        fx.px[i] = c;
    }
}

// From WLED v0.14.4 mode_flash_sparkle "Sparkle Dark" / WS2812FX Snow Sparkle (MIT): dim palette
// background with short white flashes. Intensity = how many flakes flash at once.
void fxSnowSparkle(Fx& fx) {
    struct Flake { uint16_t pos; uint16_t life; };
    const uint16_t maxFlakes = 24;
    Flake* f = fx.alloc<Flake>(maxFlakes);
    if (!f) { m8::fill(fx.px, fx.n, fx.color(0)); return; }

    const uint8_t shift = uint8_t(fx.now >> 7);
    for (uint16_t i = 0; i < fx.n; ++i)
        fx.px[i] = fx.color(uint8_t(uint32_t(i) * 256u / fx.n + shift)).scaled(72);

    uint16_t active = uint16_t(1 + ((uint32_t(fx.intensity) * (fx.n < maxFlakes ? fx.n : maxFlakes)) >> 8));
    if (active > maxFlakes) active = maxFlakes;
    for (uint16_t k = fx.steps(20); k; --k)
        for (uint16_t j = 0; j < active; ++j)
            if (f[j].life == 0 && fx.rng->chance(24)) {
                f[j].pos = uint16_t(fx.rnd(fx.n));
                f[j].life = uint16_t(20 + fx.rnd(40));
            }
    for (uint16_t j = 0; j < maxFlakes; ++j) {
        if (!f[j].life) continue;
        if (f[j].pos < fx.n) fx.px[f[j].pos] = Rgb(255, 255, 255);
        f[j].life = f[j].life > fx.dt ? uint16_t(f[j].life - fx.dt) : 0;
    }
}

// From WLED v0.14.4 mode_fairy (Aircoookie, MIT): random palette pixels with flashers that fade in
// and out; other pixels dim a little while many flashers are on. Intensity = flasher count.
void fxFairy(Fx& fx) {
    struct Flasher { uint16_t start; uint8_t dur; bool on; };
    const uint16_t n = fx.n;
    uint16_t prng = 5100;
    for (uint16_t i = 0; i < n; ++i) {
        prng = prng16(prng);
        fx.px[i] = fx.color(uint8_t(prng >> 8));
    }
    if (fx.intensity == 0) return;

    const uint8_t dist = uint8_t((255 - fx.intensity) / 28 + 1);   // 1..10
    const uint16_t count = uint16_t(n / dist + 1);
    Flasher* fl = fx.alloc<Flasher>(count);
    if (!fl) { m8::fill(fx.px, n, fx.color(0)); return; }
    const uint16_t now16 = uint16_t(fx.now);

    const uint8_t kPerZone = 6, kShimmer = 92;
    uint16_t zones = count / kPerZone;
    if (!zones) zones = 1;
    uint16_t inZone = count / zones;
    uint8_t bri[kPerZone * 2 - 1];

    for (uint16_t z = 0; z < zones; ++z) {
        const uint16_t first = uint16_t(z * inZone);
        if (z == zones - 1) inZone = uint16_t(count - inZone * (zones - 1));
        if (inZone > sizeof bri) inZone = sizeof bri;               // never happens (≤ 11), stays safe
        uint16_t sum = 0;
        for (uint16_t f = first; f < first + inZone; ++f) {
            uint16_t st = uint16_t(now16 - fl[f].start);
            if (st > fl[f].dur * 10u) {
                fl[f].on = !fl[f].on;
                fl[f].dur = fl[f].on ? uint8_t(12 + fx.rnd(12 + 31)) : uint8_t(20 + fx.rnd(6 + 31));
                fl[f].start = now16;
                if (st < 255) {
                    fl[f].start = uint16_t(fl[f].start - (255 - st));
                    fl[f].dur = uint8_t(fl[f].dur + 26 - st / 10);
                    st = uint16_t(255 - st);
                } else {
                    st = 0;
                }
            }
            if (st > 255) st = 255;
            bri[f - first] = fl[f].on ? uint8_t(st) : uint8_t(255 - st);
            sum = uint16_t(sum + bri[f - first]);
        }
        const uint8_t avg = uint8_t(sum / inZone);
        const uint8_t peak = uint8_t(255 - ((avg * kShimmer) >> 8));
        for (uint16_t f = first; f < first + inZone; ++f) {
            const uint8_t b = uint8_t(bri[f - first] * peak / 255);
            prng = prng16(prng);
            const uint32_t pos = uint32_t(f) * dist;
            if (pos < n) fx.px[pos] = fx.color(uint8_t(prng >> 8)).scaled(b);
            for (uint32_t i = pos + 1; i < pos + dist && i < n; ++i) {
                prng = prng16(prng);
                fx.px[i] = fx.color(uint8_t(prng >> 8)).scaled(peak);
            }
        }
    }
}
