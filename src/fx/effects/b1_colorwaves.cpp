// Colorwaves — Mark Kriegsman ColorWavesWithPalettes (MIT, gist kriegsman/8281905786e8b2632aeb), via WLED v0.14.4 mode_colorwaves.
#include "fx/fx.h"

using namespace m8;

// Intensity = hue spread: how far along the palette the colour walks per LED.
void fxColorwaves(Fx& fx) {
    const uint32_t t = fx.now;
    uint16_t pseudo = fx.aux1, sHue16 = fx.aux0;

    const uint8_t brightdepth = uint8_t(beatsin88(341, 96, 224, t));
    const uint16_t brightThetaInc = beatsin88(203, 25 * 256, 40 * 256, t);
    const uint8_t msMul = uint8_t(beatsin88(147, 23, 60, t));
    uint16_t hue16 = sHue16;
    const uint16_t hueInc = uint16_t(uint32_t(beatsin88(113, 60, 300, t)) * fx.intensity * 10u / 255u);

    pseudo = uint16_t(pseudo + fx.dt * msMul);
    sHue16 = uint16_t(sHue16 + fx.dt * beatsin88(400, 5, 9, t));
    uint16_t brightTheta = pseudo;

    for (uint16_t i = 0; i < fx.n; ++i) {
        hue16 = uint16_t(hue16 + hueInc);
        const uint16_t h128 = hue16 >> 7;                // triangle walk: there and back along the palette
        const uint8_t hue8 = (h128 & 0x100) ? uint8_t(255 - (h128 >> 1)) : uint8_t(h128 >> 1);

        brightTheta = uint16_t(brightTheta + brightThetaInc);
        const uint32_t b16 = uint16_t(sin16(brightTheta) + 32768);
        const uint16_t bri16 = uint16_t((b16 * b16) >> 16);
        const uint8_t bri8 = uint8_t(((uint32_t(bri16) * brightdepth) >> 16) + (255 - brightdepth));

        const Rgb c = fx.color(scale8(hue8, 240)).scaled(bri8);
        fx.px[i] = fx.px[i].lerp(c, 128);
    }
    fx.aux1 = pseudo;
    fx.aux0 = sHue16;
}
