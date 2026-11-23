// Railway — WLED v0.14.4 FX.cpp mode_railway (MIT): neighbouring LEDs swap between two colours, like crossing lights.
#include "fx/fx.h"

// Intensity = smoothness: 0 → hard switch, 255 → the cross-fade takes the whole half-cycle.
void fxRailway(Fx& fx) {
    // the two first distinct palette colours (the second is black for a one-colour palette)
    Rgb a = fx.pal->clean(0), b;
    for (uint16_t i = 1; i < fx.pal->cleanCount(); ++i)
        if (fx.pal->clean(i) != a) { b = fx.pal->clean(i); break; }

    const uint32_t dur = 128u * 40u;                     // WLED at speed 128; the speed slider scales fx.now
    const uint32_t rampDur = (dur * fx.intensity) >> 8;
    const uint32_t phase = fx.now % (2 * dur);
    const uint32_t t = phase % dur;
    uint8_t pos = 255;
    if (rampDur) { const uint32_t p0 = t * 255u / rampDur; if (p0 < 255) pos = uint8_t(p0); }
    if (phase >= dur) pos = uint8_t(255 - pos);
    const Rgb even = a.lerp(b, uint8_t(255 - pos)), odd = a.lerp(b, pos);
    for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = (i & 1) ? odd : even;
}
