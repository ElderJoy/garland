#include "fx/fx.h"

// The whole strip in the first palette colour; slowly walks the palette.
void fxSolid(Fx& fx) {
    m8::fill(fx.px, fx.n, fx.color(uint8_t(fx.now >> 8)));
    // one colour (Steady light): the drift through the palette changes nothing, so the frame is drawn once
    const Rgb a = fx.color(0);
    fx.still = fx.pal->cleanCount() == 1 && a == fx.color(85) && a == fx.color(170) && a == fx.color(255);
}

// The palette stretched along the strip, scrolling; intensity = how many repeats (1..8).
void fxGradient(Fx& fx) {
    const uint16_t reps = uint16_t(1 + (fx.intensity >> 5));
    const uint8_t shift = uint8_t(fx.now >> 4);
    for (uint16_t i = 0; i < fx.n; ++i)
        fx.px[i] = fx.color(uint8_t(uint32_t(i) * 256u * reps / fx.n + shift));
}
