// Popcorn 2: kernels pop up from the dark end of the strip, fly up and fall back like popping corn.
//
// What the viewer sees: each kernel is a 2-LED bright dot with a short fading trail behind it (2-3
// LEDs). Its position is anti-aliased between LEDs and the whole stretch it flew in a frame is drawn,
// so even a fast kernel never skips LEDs. Kernels pop at random moments, high or low.
//
// Speed = pace of the popping. Effect = number of kernels (1..21). Palette = kernel colours.
// (WLED v0.14.4 mode_popcorn physics, MIT, fixed point.)
#include "fx/fun.h"

using namespace m8;

namespace {
struct Kernel {
    int32_t pos, vel;   // Q16.16 LEDs and LEDs/step; pos < 0 = waiting to pop
    int32_t prev;       // position at the start of this frame, Q16.16 (-1 = was not flying)
    uint8_t col;
};
constexpr uint8_t kMaxKernels = 21;   // WLED ESP8266 limit
constexpr int32_t kKernelW = 2 * 256;   // kernel width, Q8
}  // namespace

void fxPopcorn2(Fx& fx) {
    Kernel* k = fx.alloc<Kernel>(kMaxKernels);
    if (!k) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    if (fx.call == 0)
        for (uint8_t i = 0; i < kMaxKernels; ++i) k[i].pos = k[i].prev = -1;

    // WLED at speed 128: gravity (0.0001 + 128/200000) * n LEDs/step², in Q16.16
    const int32_t gravity = int32_t((uint32_t(fx.n) * 97u) >> 1);
    uint8_t count = uint8_t(uint16_t(fx.intensity) * kMaxKernels / 255);
    if (count == 0) count = 1;

    for (uint8_t i = 0; i < count; ++i) k[i].prev = k[i].pos;   // where each kernel was when the frame began
    for (uint16_t s = fx.steps(24); s; --s)             // WLED frame time
        for (uint8_t i = 0; i < count; ++i) {
            if (k[i].pos >= 0) {
                k[i].pos += k[i].vel;
                k[i].vel -= gravity;
            } else if (fx.rng->u8() < 2) {              // pop
                const uint32_t peak = ((128u + fx.rnd(128)) * uint32_t(fx.n - 1)) >> 8;
                k[i].pos = 655;                          // 0.01 LED
                k[i].prev = k[i].prev < 0 ? 655 : k[i].prev;
                k[i].vel = int32_t(uint32_t(sqrt16(2u * uint32_t(gravity) * peak)) << 8);   // v = √(2gh)
                k[i].col = fx.rng->u8();
            }
        }

    m8::fill(fx.px, fx.n, Rgb());
    const int32_t top = int32_t(fx.n) * 256;
    for (uint8_t i = 0; i < count; ++i) {
        const Kernel& q = k[i];
        if (q.prev < 0) continue;                        // idle all frame
        // the stretch flown this frame, in Q8 LEDs; a kernel that landed ends at the floor
        int32_t a = q.prev >> 8, b = (q.pos < 0 ? 0 : q.pos) >> 8;
        const bool up = q.vel > 0 && q.pos >= 0;
        if (a > b) { const int32_t t = a; a = b; b = t; }
        const Rgb c = fx.color(q.col);
        const int32_t lo = a + 128 - kKernelW / 2, hi = b + 128 + kKernelW / 2;   // the kernel's edges, Q8
        // trail: 3 LEDs behind the kernel (below it while it rises, above it while it falls), fading
        for (uint8_t t = 0; t < 3; ++t) {
            const uint8_t br = uint8_t(t == 0 ? 120 : t == 1 ? 60 : 24);
            if (up) fun::span(fx, lo - (t + 1) * 256, lo - t * 256, c.scaled(br), true);
            else fun::span(fx, hi + t * 256, hi + (t + 1) * 256, c.scaled(br), true);
        }
        // the kernel: 2 LEDs wide, swept from the previous to the current position
        if (lo < top) fun::span(fx, lo, hi < top ? hi : top, c, true);
    }
}
