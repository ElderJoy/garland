// Juggle — FastLED examples/DemoReel100 (MIT), via WLED v0.14.4 mode_juggle: eight dots weave in and out of sync.
#include "fx/fx.h"

using namespace m8;

// Intensity = trail length.
void fxJuggle(Fx& fx) {
    const uint8_t fade = uint8_t(192 - (3 * fx.intensity / 4));
    for (uint16_t k = fx.steps(24); k; --k) fadeToBlackBy(fx.px, fx.n, fade);
    uint8_t hue = 0;
    for (uint16_t i = 0; i < 8; ++i, hue = uint8_t(hue + 32)) {
        const uint16_t idx = beatsin88(uint16_t((16 + 128) * (i + 7)), 0, uint16_t(fx.n - 1), fx.now);  // WLED at speed 128
        const Rgb c = fx.color(hue);
        Rgb& p = fx.px[idx];
        p = Rgb(p.r > c.r ? p.r : c.r, p.g > c.g ? p.g : c.g, p.b > c.b ? p.b : c.b);   // CRGB |=
    }
}
