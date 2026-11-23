// Fast PRNG for effects (xorshift32). Seeded once from the hardware RNG at boot,
// or with a fixed seed in tests. Replaces secureRandom()/micros() per LED.
#pragma once

#include "platform.h"

class Rng {
public:
    explicit Rng(uint32_t seed = 0x9E3779B9u) { seed_(seed); }
    void seed_(uint32_t s) { _s = s ? s : 0x9E3779B9u; }

    uint32_t next() {
        uint32_t x = _s;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        return _s = x;
    }
    uint8_t  u8()  { return uint8_t(next() >> 24); }
    uint16_t u16() { return uint16_t(next() >> 16); }
    // 0..n-1 (n = 0 → 0); multiply-shift, no division
    uint32_t below(uint32_t n) { return uint32_t((uint64_t(next()) * n) >> 32); }
    // lo..hi-1, like secureRandom(lo, hi)
    int32_t range(int32_t lo, int32_t hi) { return hi <= lo ? lo : lo + int32_t(below(uint32_t(hi - lo))); }
    bool coin() { return next() & 0x80000000u; }
    int dir() { return coin() ? 1 : -1; }
    // true with probability p/256
    bool chance(uint8_t p) { return u8() < p; }

private:
    uint32_t _s;
};
