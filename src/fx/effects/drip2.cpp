// Drip 2: drops swell at the top of the strip, fall with gravity, splash and bounce at the bottom.
//
// What the viewer sees: up to three water drops at once, each hanging from its own spot (the top end,
// and two lower ones) at its own phase: one swelling, one falling, one splashing. So the strip is
// never nearly empty. Each source glows dimly where its drop forms.
//
// Speed = pace. Effect = number of drops (1..3). Palette = drop colours (one colour per drop).
// (WLED v0.14.4 mode_drip, MIT, after youtube.com/watch?v=sru2fXh4r7k, in fixed point.)
#include "fx/fx.h"

namespace {
struct Drop {
    int32_t pos;        // Q16 pixels
    int32_t vel;        // Q16 pixels per 24 ms step (negative = falling toward 0)
    uint16_t col;       // brightness
    uint8_t state;      // 0 init, 1 forming, 2 falling, 5 bouncing
    uint8_t ready;
};
constexpr uint8_t kMaxDrops = 3;
}  // namespace

void fxDrip2(Fx& fx) {
    const uint16_t n = fx.n;
    if (n < 2) { m8::fill(fx.px, n, fx.color(0)); return; }
    Drop* d = fx.alloc<Drop>(kMaxDrops);
    if (!d) { m8::fill(fx.px, n, fx.color(0)); return; }

    const uint8_t drops = uint8_t(1 + fx.intensity * kMaxDrops / 256u);
    const int32_t gravity = -200 * int32_t(n - 1);                  // WLED speed 128: -0.00306*(n-1) px/frame²
    const uint16_t source = 12;
    // where each drop hangs: the top end, then a little lower (shorter fall) for the others
    const int32_t tops[kMaxDrops] = { int32_t(n - 1), int32_t(n - 1) * 7 / 10, int32_t(n - 1) * 45 / 100 };

    for (uint8_t j = 0; j < drops; ++j) {
        Drop& p = d[j];
        if (p.ready) continue;
        p.ready = 1;   // start every drop at another point of its cycle
        if (j == 1) { p.state = 1; p.col = 150; p.pos = int32_t(tops[j]) << 16; }
        else if (j == 2) { p.state = 2; p.col = 255; p.pos = (tops[j] * 55 / 100) << 16; p.vel = gravity * 6; }
    }
    for (uint8_t j = drops; j < kMaxDrops; ++j) d[j].ready = 0;

    for (uint16_t k = fx.steps(24); k; --k)
        for (uint8_t j = 0; j < drops; ++j) {
            Drop& p = d[j];
            if (p.state == 0) { p.pos = int32_t(tops[j]) << 16; p.vel = 0; p.col = source; p.state = 1; }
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
        fx.px[tops[j]].add(c.scaled(source));                       // the water source
        const uint16_t at = uint16_t(p.pos >> 16) < n ? uint16_t(p.pos >> 16) : uint16_t(n - 1);
        if (p.state == 1) {
            fx.px[at].add(c.scaled(uint8_t(p.col > 255 ? 255 : p.col)));
        } else if (p.state > 1 && p.pos > 0) {
            for (uint8_t i = 1; i < 7 - p.state; ++i) {
                const uint16_t q = uint16_t(at + i < n ? at + i : n - 1);
                fx.px[q].add(c.scaled(uint8_t((p.col > 255 ? 255 : p.col) / i)));
            }
            if (p.state > 2) fx.px[0].add(c.scaled(uint8_t(255 - (p.col > 255 ? 255 : p.col))));   // splash
        }
    }
}
