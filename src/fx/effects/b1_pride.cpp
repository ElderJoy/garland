// Pride 2015 — Mark Kriegsman (MIT, FastLED examples/Pride2015, gist kriegsman/964de772d64c502760e5).
#include "fx/fx.h"
#include "pal/gamma.h"

using namespace m8;

// inverse of the output brightness curve: FastLED originals are authored for raw output
static void buildUngamma(uint8_t* lut) {
    for (uint16_t v = 0; v < 256; ++v) {
        uint8_t lo = 0, hi = 255;
        while (lo < hi) {
            const uint8_t mid = uint8_t((lo + hi) >> 1);
            if (pgm_read_byte(&kBriCurve[mid]) >= v) hi = mid; else lo = uint8_t(mid + 1);
        }
        lut[v] = v ? lo : 0;
    }
}

// Own colours (HSV rainbow); intensity unused.
void fxPride(Fx& fx) {
    uint8_t* ug = fx.alloc<uint8_t>(256);
    if (!ug) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    if (ug[255] == 0) buildUngamma(ug);

    const uint32_t t = fx.now;
    uint16_t pseudo = fx.aux1, sHue16 = fx.aux0;
    const uint8_t sat8 = uint8_t(beatsin88(87, 220, 250, t));
    const uint8_t brightdepth = uint8_t(beatsin88(341, 96, 224, t));
    const uint16_t brightThetaInc = beatsin88(203, 25 * 256, 40 * 256, t);
    const uint8_t msMul = uint8_t(beatsin88(147, 23, 60, t));
    uint16_t hue16 = sHue16;
    const uint16_t hueInc = beatsin88(113, 1, 3000, t);

    pseudo = uint16_t(pseudo + fx.dt * msMul);
    sHue16 = uint16_t(sHue16 + fx.dt * beatsin88(400, 5, 9, t));
    uint16_t brightTheta = pseudo;

    for (uint16_t i = 0; i < fx.n; ++i) {
        hue16 = uint16_t(hue16 + hueInc);
        brightTheta = uint16_t(brightTheta + brightThetaInc);
        const uint32_t b16 = uint16_t(sin16(brightTheta) + 32768);
        const uint16_t bri16 = uint16_t((b16 * b16) >> 16);
        const uint8_t bri8 = uint8_t(((uint32_t(bri16) * brightdepth) >> 16) + (255 - brightdepth));
        const Rgb c = hsv(uint8_t(hue16 >> 8), sat8, bri8);
        fx.px[i] = fx.px[i].lerp(Rgb(ug[c.r], ug[c.g], ug[c.b]), 64);
    }
    fx.aux1 = pseudo;
    fx.aux0 = sHue16;
}
