// Road — the palette spread once along the garland at about 75 % brightness, drifting slowly one way.
// "Cars" drive over it both ways: soft waves of light up to full brightness and of shade down to about
// 20 % (never black), each with its own length and an easy-to-follow speed (idea: chat 2026-12-01).
// Speed = how fast everything moves. Effect = traffic (3..12 cars).
//   Road             round cars, bright and dark, both ways; they pass through each other
//   Road Headlights  each car has a bright short nose and a long fading tail, so its direction shows
//   Road Two Lanes   cars to one end are bright, cars to the other end are dark
//   Road Traffic     cars change speed, and every 15-25 s all of them stop for a red light, then go
#include "fx/fx.h"

using namespace m8;

namespace {

constexpr uint8_t kBase = 191, kFloor = 50, kMaxCars = 12;

enum : uint8_t { kRound, kLights, kLanes, kTraffic };

struct Car {
    int32_t pos;       // centre, 1/256 LED
    int16_t vel;       // now, 1/256 LED per second (sign = direction)
    int16_t cruise;    // the speed it wants
    uint8_t len;       // half-length, LEDs
    uint8_t depth;     // how far from road level, 0..255
    int8_t sgn;        // +1 light, -1 shade
    bool on;
};

struct Road {
    Car car[kMaxCars];
    uint32_t redAt, redFrom, redLen;
    bool red;
};

void spawn(Fx& fx, Car& c, uint8_t mode, bool anywhere) {
    const bool right = fx.rng->u8() & 1;
    const int32_t v = fx.rng->range(3 * 256, 15 * 256);              // 3..15 LEDs per second
    c.cruise = int16_t(right ? v : -v);
    c.vel = mode == kTraffic && !anywhere ? int16_t(c.cruise / 2) : c.cruise;
    c.len = uint8_t(fx.rng->range(2, 13));
    c.sgn = int8_t(mode == kLanes ? (right ? 1 : -1) : (fx.rng->u8() < 140 ? 1 : -1));
    c.depth = uint8_t(fx.rng->range(170, 256));
    const int32_t tail = c.len * (mode == kLights ? 3 : 1) + 2;
    if (anywhere) c.pos = fx.rng->range(0, fx.n) * 256;
    else c.pos = right ? -(tail + fx.rng->range(0, 20)) * 256 : (int32_t(fx.n) + tail + fx.rng->range(0, 20)) * 256;
    c.on = true;
}

// 255 at the car's middle, 0 at its ends; Headlights: short sharp nose, long soft tail
uint8_t shape(const Car& c, int32_t i, uint8_t mode) {
    int32_t d = i * 256 + 128 - c.pos;                // + ahead of the centre when driving right
    if (c.vel < 0 || (c.vel == 0 && c.cruise < 0)) d = -d;
    int32_t half = int32_t(c.len) * 256;
    if (mode == kLights) half = d > 0 ? half / 3 + 128 : half * 3;
    if (d < 0) d = -d;
    if (d >= half) return 0;
    return ease8InOutCubic(uint8_t(255 - d * 255 / half));
}

void road(Fx& fx, uint8_t mode) {
    Road* r = fx.alloc<Road>();
    const uint8_t drift = uint8_t(fx.now >> 9);       // the palette passes by in about 2 minutes
    if (!r) { for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = fx.color(uint8_t(uint32_t(i) * 256u / fx.n + drift)).scaled(kBase); return; }
    const uint8_t count = uint8_t(3 + fx.intensity * 9u / 255u);
    if (fx.call == 0) {
        for (uint8_t k = 0; k < count; ++k) spawn(fx, r->car[k], mode, true);
        r->redAt = fx.now + fx.rng->range(15000, 25000);
    }

    // red light: everyone brakes, waits 2-4 s, then pulls away
    if (mode == kTraffic) {
        if (!r->red && int32_t(fx.now - r->redAt) >= 0) { r->red = true; r->redFrom = fx.now; r->redLen = fx.rng->range(3500, 5500); }
        if (r->red && fx.now - r->redFrom > r->redLen) {
            r->red = false; r->redAt = fx.now + fx.rng->range(15000, 25000);
        }
    }

    for (uint8_t k = 0; k < kMaxCars; ++k) {
        Car& c = r->car[k];
        if (k >= count) { c.on = false; continue; }
        if (!c.on) spawn(fx, c, mode, false);
        if (mode == kTraffic) {
            if (fx.rng->below(4000) < fx.dt) {        // about every 4 s: a new wish speed, same direction
                const int32_t v = fx.rng->range(3 * 256, 15 * 256);
                c.cruise = int16_t(c.cruise < 0 ? -v : v);
            }
            const int32_t want = r->red ? 0 : c.cruise;
            const int32_t acc = 8 * 256 * int32_t(fx.dt) / 1000;    // 8 LEDs/s per second
            int32_t v = c.vel;
            v = v < want ? (v + acc > want ? want : v + acc) : (v - acc < want ? want : v - acc);
            c.vel = int16_t(v);
        }
        c.pos += int32_t(c.vel) * fx.dt / 1000;
        const int32_t tail = (c.len * (mode == kLights ? 3 : 1) + 2) * 256;
        if (c.pos > int32_t(fx.n) * 256 + tail + 20 * 256 || c.pos < -tail - 20 * 256) c.on = false;
    }

    for (uint16_t i = 0; i < fx.n; ++i) {
        int32_t f = 0;
        for (uint8_t k = 0; k < count; ++k)
            if (r->car[k].on) f += r->car[k].sgn * int32_t(r->car[k].depth) * shape(r->car[k], i, mode) / 255;
        if (f > 255) f = 255;
        if (f < -255) f = -255;
        const uint8_t lvl = f < 0 ? uint8_t(kBase + f * (kBase - kFloor) / 255) : uint8_t(kBase + f * (255 - kBase) / 255);
        fx.px[i] = fx.color(uint8_t(uint32_t(i) * 256u / fx.n + drift)).scaled(lvl);
    }
}

}  // namespace

void fxRoad(Fx& fx) { road(fx, kRound); }
void fxRoadLights(Fx& fx) { road(fx, kLights); }
void fxRoadLanes(Fx& fx) { road(fx, kLanes); }
void fxRoadTraffic(Fx& fx) { road(fx, kTraffic); }
