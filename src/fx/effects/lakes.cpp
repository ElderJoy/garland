// Lakes — the palette spread once from one end of the garland to the other, drifting slowly one way
// at about 75 % brightness. Over it float darker and brighter "lakes": deepest in the middle, fading
// smoothly to their shores; they move, cross, widen and narrow (idea: chat 2026-11-30, after the
// Noise effect at 40 % zoom). Speed = how fast everything moves. Effect = lake size.
//   Lakes            two noise layers drifting opposite ways; where they meet lakes merge or split
//   Drifting Lakes   separate lakes, dark and bright, each with its own speed and direction; they
//                    pass through each other (dark + dark = deeper, dark + bright cancel)
//   Shadow Lakes     the same, dark lakes only, on a slightly brighter shore
//   Colour Lakes     the noise lakes, and a lake also shifts the colour under it (dark one way, bright the other)
//   Breathing Lakes  lakes that barely wander but slowly grow and shrink, deepen and fade
#include "fx/fx.h"
#include "fx/noise.h"

using namespace m8;

namespace {

// field f -255 (deepest dark) .. 0 (shore level) .. 255 (brightest) → brightness around base
uint8_t level(int32_t f, uint8_t base) {
    if (f < -255) f = -255;
    if (f > 255) f = 255;
    return f < 0 ? uint8_t(base + f * (base - 6) / 255) : uint8_t(base + f * (255 - base) / 255);
}

// the palette spread start → end along the garland, shifted by drift
Rgb spread(const Fx& fx, uint16_t i, uint8_t drift, int32_t shift = 0) {
    return fx.color(uint8_t(uint32_t(i) * 256u / fx.n + drift + shift));
}

uint8_t drift(const Fx& fx) { return uint8_t(fx.now >> 9); }   // one notch per ~0.5 s: the whole palette in ~2 min

void noiseLakes(Fx& fx, bool colour) {
    const uint32_t cell = 10u + fx.intensity * 40u / 255u;           // LEDs per noise cell
    const uint32_t step = 65536u / cell;
    const uint64_t t = fx.now;
    const uint32_t xA = uint32_t(t * step * 3u / 1000u);             // ~3 LEDs/s one way
    const uint32_t xB = 0x80000000u - uint32_t(t * step * 2u / 1000u) + 0x1234567u;   // ~2 LEDs/s the other
    const uint32_t yA = uint32_t(t * 16u), yB = uint32_t(t * 11u) + 0x40000000u;        // shapes change over a few s
    const uint8_t d = drift(fx);
    for (uint16_t i = 0; i < fx.n; ++i) {
        const int32_t a = inoise16(xA + i * step, yA), b = inoise16(xB + i * step, yB);
        const int32_t f = (a + b - 65536) / 80;
        fx.px[i] = spread(fx, i, d, colour ? f / 5 : 0).scaled(level(f, 191));
    }
}

struct Lake {
    int32_t pos;      // centre, 1/256 LED
    int16_t vel;      // 1/256 LED per second
    uint8_t w;        // half-width, LEDs
    uint8_t depth;
    uint8_t ph, rate; // breathing phase and speed
    int8_t sgn;       // -1 dark, +1 bright
};

enum : uint8_t { kMixed, kDark, kBreathing };

void blobLakes(Fx& fx, uint8_t mode) {
    const uint8_t count = uint8_t(fx.n / 24 < 3 ? 3 : fx.n / 24 > 8 ? 8 : fx.n / 24);
    Lake* L = fx.alloc<Lake>(8);
    if (!L) { for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = spread(fx, i, drift(fx)).scaled(191); return; }
    const uint8_t size = uint8_t(3 + fx.intensity * 14u / 255u);    // typical half-width, LEDs
    const int32_t margin = int32_t(size) * 2 + 4;
    const int32_t span = int32_t(fx.n) + 2 * margin;
    if (fx.call == 0) {
        for (uint8_t k = 0; k < count; ++k) {
            Lake& l = L[k];
            l.pos = (fx.rng->range(0, span) - margin) * 256;
            const int32_t v = mode == kBreathing ? fx.rng->range(40, 150) : fx.rng->range(250, 1000);
            l.vel = int16_t(k & 1 ? -v : v);
            l.w = uint8_t(size * fx.rng->range(70, 131) / 100);
            l.sgn = int8_t(mode == kDark || (k % 3) != 2 ? -1 : 1);  // mixed: two dark for each bright
            l.depth = uint8_t(l.sgn < 0 ? fx.rng->range(190, 256) : fx.rng->range(140, 221));
            l.ph = uint8_t(fx.rng->u8());
            l.rate = uint8_t(mode == kBreathing ? fx.rng->range(5, 12) : fx.rng->range(8, 20));
        }
    }
    int32_t wq[8];
    int32_t dq[8];
    for (uint8_t k = 0; k < count; ++k) {
        Lake& l = L[k];
        l.pos += int32_t(l.vel) * fx.dt / 1000;
        if (l.pos > (int32_t(fx.n) + margin) * 256) l.pos -= span * 256;
        if (l.pos < -margin * 256) l.pos += span * 256;
        const uint8_t b = sin8(uint8_t(l.ph + uint32_t(fx.now) * l.rate / 4096u));
        if (mode == kBreathing) {    // width 0.3..1.6×, depth 0.2..1×, in step
            wq[k] = int32_t(l.w) * (77 + b * 333 / 255) ;
            dq[k] = l.depth * (51 + b * 204 / 255) / 255;
        } else {                     // width 0.6..1.4×, steady depth
            wq[k] = int32_t(l.w) * (154 + b * 205 / 255);
            dq[k] = l.depth;
        }
        if (wq[k] < 256) wq[k] = 256;
    }
    const uint8_t d = drift(fx), base = mode == kDark ? 205 : 191;
    for (uint16_t i = 0; i < fx.n; ++i) {
        int32_t f = 0;
        for (uint8_t k = 0; k < count; ++k) {
            int32_t dist = int32_t(i) * 256 + 128 - L[k].pos;
            if (dist < 0) dist = -dist;
            if (dist >= wq[k]) continue;
            const uint8_t prof = ease8InOutCubic(uint8_t(255 - dist * 255 / wq[k]));   // 255 in the middle, 0 at the shore
            f += L[k].sgn * dq[k] * prof / 255;
        }
        fx.px[i] = spread(fx, i, d).scaled(level(f, base));
    }
}

}  // namespace

void fxLakes(Fx& fx) { noiseLakes(fx, false); }
void fxColourLakes(Fx& fx) { noiseLakes(fx, true); }
void fxDriftingLakes(Fx& fx) { blobLakes(fx, kMixed); }
void fxShadowLakes(Fx& fx) { blobLakes(fx, kDark); }
void fxBreathingLakes(Fx& fx) { blobLakes(fx, kBreathing); }
