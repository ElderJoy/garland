// Sinelon — FastLED examples/DemoReel100 (MIT), via WLED v0.14.4 sinelon_base: a dot sweeps back and forth with a trail.
#include "fx/fx.h"

using namespace m8;

// Intensity = trail length.
void fxSinelon(Fx& fx) {
    const uint8_t fade = uint8_t(1 + (((255 - fx.intensity) * 3) >> 4));
    for (uint16_t k = fx.steps(20); k; --k) fadeToBlackBy(fx.px, fx.n, fade);

    const uint16_t last = uint16_t(fx.n - 1);
    const uint16_t pos = beatsin16(128 / 10, 0, last, fx.now);     // WLED at speed 128
    if (fx.call == 0) fx.aux0 = pos;
    const Rgb c = fx.color(last ? uint8_t(uint32_t(pos) * 255u / last) : 0);
    fx.px[pos] = c;
    uint16_t prev = fx.aux0 > last ? last : fx.aux0;     // fill the gap since the previous frame
    while (prev != pos) { fx.px[prev] = c; prev = prev < pos ? uint16_t(prev + 1) : uint16_t(prev - 1); }
    fx.aux0 = pos;
}
