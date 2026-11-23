// TwinkleFox — Mark Kriegsman (MIT): gist kriegsman/756ea6dcae8e30845b5a, via WLED v0.14.4 FX.cpp twinklefox_base.
#include "fx/fx.h"

using namespace m8;

// One LED's colour from its own clock: fast attack/slow decay triangle, slow cycle picks hue and on/off.
static Rgb oneTwinkle(const Fx& fx, uint32_t ms, uint8_t salt, uint8_t density) {
    const uint16_t ticks = uint16_t(ms >> 4);            // FastLED TWINKLE_SPEED 4
    const uint8_t fast = uint8_t(ticks);
    uint16_t slow16 = uint16_t((ticks >> 8) + salt);
    slow16 = uint16_t(slow16 + sin8(uint8_t(slow16)));
    slow16 = uint16_t(slow16 * 2053u + 1384u);
    const uint8_t slow8 = uint8_t((slow16 & 0xFF) + (slow16 >> 8));

    uint8_t bright = 0;
    if (((slow8 & 0x0E) / 2) < density) {
        uint8_t ph = fast;
        if (ph < 86) bright = uint8_t(ph * 3);
        else { ph = uint8_t(ph - 86); bright = uint8_t(255 - (ph + ph / 2)); }
    }
    if (!bright) return Rgb();
    // NOBLEND on a 16-entry palette = the entry at a multiple of 16
    Rgb c = fx.color(uint8_t((slow8 - salt) & 0xF0)).scaled(bright);
    if (fast >= 128) {                                   // incandescent bulbs cool toward red as they dim
        const uint8_t cooling = uint8_t((fast - 128) >> 4);
        c.g = qsub8(c.g, cooling);
        c.b = qsub8(c.b, uint8_t(cooling * 2));
    }
    return c;
}

// Intensity = density: 0 → 1/8 of the LEDs twinkle, 255 → all of them.
void fxTwinkleFox(Fx& fx) {
    const uint8_t density = uint8_t((fx.intensity >> 5) + 1);
    uint16_t prng = 11337;                               // reset every frame: per-LED parameters stay fixed
    for (uint16_t i = 0; i < fx.n; ++i) {
        prng = uint16_t(prng * 2053u + 1384u);
        const uint16_t offset = prng;
        prng = uint16_t(prng * 2053u + 1384u);
        const uint8_t mulQ53 = uint8_t(((((prng & 0xFF) >> 4) + (prng & 0x0F)) & 0x0F) + 0x08);
        // 32-bit wrap is fine: only bits 4..19 of the clock are used
        const uint32_t clock = ((fx.now * mulQ53) >> 3) + offset;
        fx.px[i] = oneTwinkle(fx, clock, uint8_t(prng >> 8), density);
    }
}
