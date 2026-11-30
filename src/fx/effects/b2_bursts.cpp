// Batch 2, bursts and particles: Starburst, Fireworks, Drip.
#include "fx/fx.h"

// From WLED v0.14.4 mode_starburst (MIT), floats replaced by fixed point: bursts flash white, throw
// mirrored fragments that slow down, then fade. Intensity = how often bursts start.
namespace {
const uint8_t kFrag = 8;
struct Star {
    uint32_t birth;           // fx.now at ignition
    int32_t vel;              // Q8 pixels per second, decays 3/s
    int16_t frag[kFrag];      // Q8 offset from pos (fragments fly both ways, mirrored)
    uint16_t pos;
    Rgb color;
    uint8_t nfrag;            // 0 = idle
};
}  // namespace

void fxStarburst(Fx& fx) {
    const uint16_t n = fx.n;
    uint16_t count = uint16_t(1 + (n >> 3));
    if (count > 24) count = 24;
    Star* stars = fx.alloc<Star>(count);
    if (!stars) { m8::fill(fx.px, n, fx.color(0)); return; }

    const uint32_t now = fx.now;
    const int32_t maxSpeed = 375 * 256;
    const uint32_t ignition = 250, fadeTime = 1500;
    const uint32_t odds = 28u + fx.intensity * 213u / 255u;        // launch chance per 24 ms step, /4096 (1/144 .. 1/17)

    for (uint16_t k = fx.steps(24); k; --k)
        for (uint16_t j = 0; j < count; ++j) {
            Star& s = stars[j];
            if (s.nfrag || fx.rnd(4096) >= odds) continue;
            s.pos = uint16_t(n > 1 ? fx.rnd(n - 1u) : 0);
            const uint32_t mult = fx.rng->u8();
            s.vel = int32_t((uint64_t(maxSpeed) * fx.rng->u8() * mult) / (255u * 255u));
            s.color = fx.color(fx.rng->u8());
            s.birth = now;
            s.nfrag = uint8_t(fx.rng->range(3, 10));
            if (s.nfrag > kFrag) s.nfrag = kFrag;
            for (uint8_t i = 0; i < kFrag; ++i) s.frag[i] = 0;
        }

    m8::fill(fx.px, n, Rgb());
    const int32_t dt = fx.dt;
    for (uint16_t j = 0; j < count; ++j) {
        Star& s = stars[j];
        if (!s.nfrag) continue;
        for (uint8_t i = 0; i < s.nfrag; ++i) {
            const int32_t var = i >> 1;                              // fragment speed class 0..3
            int32_t f = s.frag[i] + s.vel * dt * var / 3000;
            if (f > 32767) f = 32767;
            s.frag[i] = int16_t(f);
        }
        s.vel -= s.vel * 3 * dt / 1000;

        const uint32_t age = now - s.birth;
        Rgb c = s.color;
        uint32_t fade = 0;                                           // 0..255
        if (age < ignition) {
            c = Rgb(255, 255, 255).lerp(s.color, uint8_t(age * 254u / ignition));
        } else if (age > ignition + fadeTime) {
            s.nfrag = 0;                                             // burnt out
            continue;
        } else {
            fade = (age - ignition) * 255u / fadeTime;
            c = s.color.lerp(Rgb(), uint8_t(fade));
        }
        const int32_t size = int32_t(255 - fade) * 2;                // Q8, 2 px → 0
        for (uint8_t idx = 0; idx < s.nfrag * 2; ++idx) {
            const int32_t off = s.frag[idx >> 1];
            const int32_t loc = (int32_t(s.pos) << 8) + ((idx & 1) ? -off : off);
            int32_t start = (loc - size) / 256, end = (loc + size) / 256;
            if (start < 0) start = 0;
            if (start == end) ++end;
            if (end > int32_t(n)) end = n;
            for (int32_t p = start; p < end; ++p) fx.px[p] = c;
        }
    }
}

// From WLED v0.14.4 mode_fireworks (MIT): random palette sparks that blur and fade.
// Intensity = spark frequency, linear from 1 in 10 to every try.
void fxFireworks(Fx& fx) {
    const uint16_t n = fx.n;
    if (fx.call == 0) fx.aux0 = fx.aux1 = 0xFFFF;                    // no spark yet
    const uint16_t tries = uint16_t(n / 20 > 1 ? n / 20 : 1);
    const uint32_t odds = 410u + fx.intensity * 3686u / 255u;      // spark chance per try, /4096 (1/10 .. 1): linear

    for (uint16_t k = fx.steps(24); k; --k) {
        m8::fadeToBlackBy(fx.px, n, 64);                             // WLED fade_out(128)
        const bool v1 = fx.aux0 < n, v2 = fx.aux1 < n;
        const Rgb s1 = v1 ? fx.px[fx.aux0] : Rgb(), s2 = v2 ? fx.px[fx.aux1] : Rgb();
        m8::blur1d(fx.px, n, 16);
        if (v1) fx.px[fx.aux0] = s1;                                 // sparks keep their colour
        if (v2) fx.px[fx.aux1] = s2;
        for (uint16_t i = 0; i < tries; ++i)
            if (fx.rnd(4096) < odds) {
                const uint16_t at = uint16_t(fx.rnd(n));
                fx.px[at] = fx.color(fx.rng->u8());
                fx.aux1 = fx.aux0;
                fx.aux0 = at;
            }
    }
}

// From WLED v0.14.4 mode_drip (MIT, after youtube.com/watch?v=sru2fXh4r7k), floats replaced by
// fixed point: drops swell at the far end, fall with gravity and splash. Intensity = drops (1..4).
namespace {
struct Drop {
    int32_t pos;        // Q16 pixels
    int32_t vel;        // Q16 pixels per 24 ms step (negative = falling toward 0)
    uint16_t col;       // brightness
    uint8_t state;      // 0 init, 1 forming, 2 falling, 5 bouncing
};
}  // namespace

void fxDrip(Fx& fx) {
    const uint16_t n = fx.n;
    if (n < 2) { m8::fill(fx.px, n, fx.color(0)); return; }
    const uint8_t maxDrops = 4;
    Drop* d = fx.alloc<Drop>(maxDrops);
    if (!d) { m8::fill(fx.px, n, fx.color(0)); return; }

    const uint8_t drops = uint8_t(1 + (fx.intensity >> 6));
    const int32_t gravity = -200 * int32_t(n - 1);                  // WLED speed 128: -0.00306*(n-1) px/frame²
    const int32_t top = int32_t(n - 1) << 16;
    const uint16_t source = 12;

    for (uint16_t k = fx.steps(24); k; --k)
        for (uint8_t j = 0; j < drops; ++j) {
            Drop& p = d[j];
            if (p.state == 0) { p.pos = top; p.vel = 0; p.col = source; p.state = 1; }
            if (p.state == 1) {
                if (p.col > 255) p.col = 255;
                p.col = uint16_t(p.col + 3);                         // swelling
                if (fx.rng->u8() < p.col / 10) { p.state = 2; p.col = 255; }
            } else if (p.pos > 0) {                                  // falling
                p.pos += p.vel;
                if (p.pos < 0) p.pos = 0;
                p.vel += gravity;
            } else if (p.state > 2) {                                // second hit: form again
                p.state = 0;
                p.col = source;
            } else {                                                 // first hit: bounce
                p.vel = -p.vel / 4;
                p.pos += p.vel;
                p.col = source * 2;
                p.state = 5;
            }
        }

    m8::fill(fx.px, n, Rgb());
    for (uint8_t j = 0; j < drops; ++j) {
        const Drop& p = d[j];
        const Rgb c = fx.color(uint8_t(j * 64));
        fx.px[n - 1] = c.scaled(source);                            // the water source
        const uint16_t at = uint16_t(p.pos >> 16) < n ? uint16_t(p.pos >> 16) : uint16_t(n - 1);
        if (p.state == 1) {
            fx.px[at] = c.scaled(uint8_t(p.col > 255 ? 255 : p.col));
        } else if (p.state > 1 && p.pos > 0) {
            for (uint8_t i = 1; i < 7 - p.state; ++i) {
                const uint16_t q = uint16_t(at + i < n ? at + i : n - 1);
                fx.px[q] = c.scaled(uint8_t((p.col > 255 ? 255 : p.col) / i));
            }
            if (p.state > 2) fx.px[0] = c.scaled(uint8_t(255 - (p.col > 255 ? 255 : p.col)));   // splash
        }
    }
}
