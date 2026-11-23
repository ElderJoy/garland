// Bouncing Balls — WLED v0.14.4 FX.cpp mode_bouncing_balls (MIT; Danny Wilson idea), fixed-point instead of float.
#include "fx/fx.h"

namespace {
struct Ball { uint32_t lastBounce; int32_t v; };    // v: impact velocity, Q16.16 strip heights per second
constexpr uint8_t kMaxBalls = 16;
constexpr int64_t kHalfG = 321454;                  // 0.5 * 9.81 in Q16.16
constexpr int32_t kKick = 290277;                   // sqrt(2 * 9.81) in Q16.16
}  // namespace

// Intensity = number of balls, 1..16.
void fxBouncingBalls(Fx& fx) {
    Ball* b = fx.alloc<Ball>(kMaxBalls);
    if (!b) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    const uint32_t now = fx.now;
    if (fx.call == 0)
        for (uint8_t i = 0; i < kMaxBalls; ++i) b[i].lastBounce = now;

    const uint8_t count = uint8_t(uint16_t(fx.intensity) * (kMaxBalls - 1) / 255 + 1);
    m8::fill(fx.px, fx.n, Rgb());
    for (uint8_t i = 0; i < count; ++i) {
        const uint32_t ms = (now - b[i].lastBounce) / 2;            // WLED time divisor at speed 128
        const int64_t t = (int64_t(ms) << 16) / 1000;                // seconds, Q16.16
        int64_t h = ((int64_t(b[i].v) * t) >> 16) - ((((kHalfG * t) >> 16) * t) >> 16);
        if (h <= 0) {
            h = 0;
            const int64_t damp = 58982 - (int64_t(65536) * i) / (int32_t(count) * count);   // 0.9 - i/count²
            b[i].v = int32_t((int64_t(b[i].v) * damp) >> 16);
            b[i].lastBounce = now;
            if (b[i].v < 983)                                        // < 0.015: kick it again
                b[i].v = int32_t(int64_t(kKick) * fx.rng->range(5, 11) / 10);
        } else if (h > 65536) {
            continue;
        }
        uint32_t pos = uint32_t((h * (fx.n - 1) + 32768) >> 16);
        if (pos >= fx.n) pos = fx.n - 1u;
        fx.px[pos] = fx.color(uint8_t(i * (256 / (count > 8 ? count : 8))));
    }
}
