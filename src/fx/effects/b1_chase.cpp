// Tri-colour Chase — WLED v0.14.4 FX.cpp tricolor_chase (MIT, from WS2812FX): blocks of three colours step along.
#include "fx/fx.h"

// up to `want` distinct palette colours; missing ones stay black
static uint8_t distinctColours(const Palette& p, Rgb* out, uint8_t want) {
    uint8_t k = 0;
    for (uint16_t i = 0; i < p.cleanCount() && k < want; ++i) {
        const Rgb c = p.clean(i);
        bool dup = false;
        for (uint8_t j = 0; j < k; ++j) dup |= out[j] == c;
        if (!dup) out[k++] = c;
    }
    for (uint8_t j = k; j < want; ++j) out[j] = Rgb();
    return k;
}

// Intensity = block size, 1..16 LEDs per colour.
void fxTriColorChase(Fx& fx) {
    Rgb c[3];
    distinctColours(*fx.pal, c, 3);
    const uint32_t cycleMs = 50 + (127 << 1);            // WLED at speed 128; the speed slider scales fx.now
    const uint16_t width = uint16_t(1 + (fx.intensity >> 4));
    const uint16_t period = uint16_t(width * 3);
    uint16_t index = uint16_t((fx.now / cycleMs) % period);
    for (uint16_t i = 0; i < fx.n; ++i, ++index) {
        if (index >= period) index = 0;
        const Rgb col = index >= 2 * width ? c[2] : index >= width ? c[1] : c[0];
        fx.px[fx.n - 1 - i] = col;
    }
}
