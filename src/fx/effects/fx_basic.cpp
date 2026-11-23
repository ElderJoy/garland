#include "fx/fx.h"

// The whole strip in the first palette colour; slowly walks the palette.
void fxSolid(Fx& fx) {
    m8::fill(fx.px, fx.n, fx.color(uint8_t(fx.now >> 8)));
}

// The palette stretched along the strip, scrolling; intensity = how many repeats (1..8).
void fxGradient(Fx& fx) {
    const uint16_t reps = uint16_t(1 + (fx.intensity >> 5));
    const uint8_t shift = uint8_t(fx.now >> 4);
    for (uint16_t i = 0; i < fx.n; ++i)
        fx.px[i] = fx.color(uint8_t(uint32_t(i) * 256u * reps / fx.n + shift));
}
