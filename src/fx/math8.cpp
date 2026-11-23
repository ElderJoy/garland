#include "fx/math8.h"

namespace m8 {

// FastLED hsv2rgb_rainbow (MIT), without the optional yellow/green boosts.
Rgb hsv(uint8_t hue, uint8_t sat, uint8_t val) {
    const uint8_t offset = hue & 0x1F;
    const uint8_t offset8 = uint8_t(offset << 3);
    const uint8_t third = scale8(offset8, 85);
    uint8_t r = 0, g = 0, b = 0;
    if (!(hue & 0x80)) {
        if (!(hue & 0x40)) {
            if (!(hue & 0x20)) { r = 255 - third; g = third; b = 0; }               // R → O
            else               { r = 171; g = 85 + third; b = 0; }                  // O → Y
        } else {
            if (!(hue & 0x20)) { const uint8_t tt = scale8(offset8, 170);           // Y → G
                                 r = 171 - tt; g = 170 + third; b = 0; }
            else               { r = 0; g = 255 - third; b = third; }               // G → A
        }
    } else {
        if (!(hue & 0x40)) {
            if (!(hue & 0x20)) { const uint8_t tt = scale8(offset8, 170);           // A → B
                                 r = 0; g = 171 - tt; b = 85 + tt; }
            else               { r = third; g = 0; b = 255 - third; }               // B → P
        } else {
            if (!(hue & 0x20)) { r = 85 + third; g = 0; b = 171 - third; }          // P → K
            else               { r = 170 + third; g = 0; b = 85 - third; }          // K → R
        }
    }
    if (sat != 255) {
        if (sat == 0) { r = g = b = 255; }
        else {
            const uint8_t desat = 255 - sat;
            const uint8_t brightness_floor = scale8(desat, desat);
            const uint8_t satscale = 255 - brightness_floor;
            r = uint8_t(scale8(r, satscale) + brightness_floor);
            g = uint8_t(scale8(g, satscale) + brightness_floor);
            b = uint8_t(scale8(b, satscale) + brightness_floor);
        }
    }
    if (val != 255) {
        val = scale8_video(val, val);
        r = scale8(r, val); g = scale8(g, val); b = scale8(b, val);
    }
    return Rgb(r, g, b);
}

}  // namespace m8
