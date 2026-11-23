// 24-bit colour with integer-only helpers.
#pragma once

#include "platform.h"

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;

    constexpr Rgb() = default;
    constexpr Rgb(uint8_t ir, uint8_t ig, uint8_t ib) : r(ir), g(ig), b(ib) {}
    constexpr Rgb(uint32_t code) : r((code >> 16) & 0xFF), g((code >> 8) & 0xFF), b(code & 0xFF) {}

    bool operator==(const Rgb& o) const { return r == o.r && g == o.g && b == o.b; }
    bool operator!=(const Rgb& o) const { return !(*this == o); }
    bool isBlack() const { return (r | g | b) == 0; }
    uint32_t code() const { return (uint32_t(r) << 16) | (uint32_t(g) << 8) | b; }

    // w = 0 → this, w = 255 → o exactly (8-bit linear blend, no floats)
    Rgb lerp(const Rgb& o, uint8_t w) const {
        const uint16_t wb = uint16_t(w + (w >> 7)), wa = uint16_t(256 - wb);
        return Rgb(uint8_t((r * wa + o.r * wb) >> 8), uint8_t((g * wa + o.g * wb) >> 8), uint8_t((b * wa + o.b * wb) >> 8));
    }
    // brightness 0..255, 255 keeps the colour
    Rgb scaled(uint8_t k) const {
        const uint16_t s = uint16_t(k) + 1;
        return Rgb(uint8_t((r * s) >> 8), uint8_t((g * s) >> 8), uint8_t((b * s) >> 8));
    }
    // subtract k from every channel, clamped at 0
    Rgb& fade(uint8_t k) { return fade3(k, k, k); }
    Rgb& fade3(uint8_t dr, uint8_t dg, uint8_t db) {
        r = r > dr ? r - dr : 0;
        g = g > dg ? g - dg : 0;
        b = b > db ? b - db : 0;
        return *this;
    }
    // per-channel saturating add
    Rgb& add(const Rgb& o) {
        r = r + o.r > 255 ? 255 : r + o.r;
        g = g + o.g > 255 ? 255 : g + o.g;
        b = b + o.b > 255 ? 255 : b + o.b;
        return *this;
    }
    // scale up so the strongest channel is 255
    Rgb maxBright() const {
        uint8_t m = r > g ? r : g;
        m = m > b ? m : b;
        if (m == 0 || m == 255) return *this;
        return Rgb(uint8_t(r * 255u / m), uint8_t(g * 255u / m), uint8_t(b * 255u / m));
    }
    // Manhattan distance, 0..765 (ESPurna garland's howCloseTo)
    int dist(const Rgb& o) const {
        return abs8(int(r) - o.r) + abs8(int(g) - o.g) + abs8(int(b) - o.b);
    }

private:
    static int abs8(int v) { return v < 0 ? -v : v; }
};
