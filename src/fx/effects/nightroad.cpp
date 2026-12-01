// Night Road — the whole garland is the road: one palette colour at about 30 % brightness that slowly
// turns through the palette. 4-8 cars drive along it both ways at different speeds: a white headlight
// in front, a red tail light behind, and between them a body in the palette colour that stands out
// most from the road (idea: chat 2026-12-01). Cars move smoothly between LEDs.
// Speed = how fast everything moves. Effect = traffic (4..8 cars).
//   Night Road             cars pass through each other
//   Night Road Traffic     a car that catches up with a slower one brakes and follows it, and its tail
//                          light flares while it brakes; oncoming cars still pass through. Now and then a
//                          fast car with a white-blue-red flashing light (its front 3 LEDs) comes and overtakes everyone
//   Night Road Headlights  headlights light up the road ahead of each car, tail lights glow faintly behind
#include "fx/fx.h"

using namespace m8;

namespace {

constexpr uint8_t kRoadLevel = 78, kMaxCars = 8;
enum : uint8_t { kPlain, kTraffic, kBeams };

struct Car {
    int32_t pos;      // left end, 1/256 LED
    int16_t vel;      // 1/256 LED per second, sign = direction
    int16_t cruise;   // the speed it likes
    uint8_t len;      // LEDs, head and tail included
    uint8_t rank;     // body colour: 0 = the palette colour farthest from the road, 1 = second farthest
    bool braking, on;
    bool chaser;      // Traffic: never brakes for others, overtakes; flashing headlight
};

void spawn(Fx& fx, Car& c, bool anywhere) {
    const bool right = fx.rng->u8() & 1;
    const int32_t v = fx.rng->range(4 * 256, 18 * 256);       // 4..18 LEDs per second
    c.cruise = c.vel = int16_t(right ? v : -v);
    c.len = uint8_t(fx.rng->range(4, 11));
    c.rank = uint8_t(fx.rng->u8() & 1);
    c.braking = false;
    c.chaser = false;
    const int32_t back = fx.rng->range(0, 8);           // enters almost at once
    if (anywhere) c.pos = fx.rng->range(0, fx.n) * 256;
    else c.pos = right ? -(c.len + back) * 256 : (int32_t(fx.n) + back) * 256;
    c.on = true;
}

// body colours: the two clean palette colours farthest from the road colour
void bodies(const Fx& fx, const Rgb& road, Rgb out[2]) {
    int16_t best[2] = {-1, -1};
    const uint8_t nc = fx.pal->cleanCount();
    for (uint8_t j = 0; j < nc; ++j) {
        const Rgb c = fx.pal->clean(j).maxBright();
        const int16_t d = int16_t(c.dist(road.maxBright()));
        if (d > best[0]) { best[1] = best[0]; out[1] = out[0]; best[0] = d; out[0] = c; }
        else if (d > best[1]) { best[1] = d; out[1] = c; }
    }
    if (best[0] < 0) out[0] = Rgb(255, 200, 80);
    if (best[1] < 0) out[1] = out[0];
}

// colour of car segment k (0 = left end), or under when k is outside the car
Rgb segment(const Car& c, int32_t k, const Rgb& body, const Rgb& under, bool flare, const Rgb& light) {
    if (k < 0 || k >= c.len) return under;
    const bool right = c.vel > 0 || (c.vel == 0 && c.cruise > 0);
    const int32_t head = right ? c.len - 1 : 0, tail = right ? 0 : c.len - 1;
    if (k == head || (c.chaser && (right ? k >= head - 2 : k <= head + 2))) return light;   // chaser: 3 flashing LEDs
    if (k == tail) return flare ? Rgb(255, 0, 0) : Rgb(170, 0, 0);
    return body.scaled(210);
}

void nightRoad(Fx& fx, uint8_t mode) {
    Car* cars = fx.alloc<Car>(kMaxCars);
    const Rgb road = fx.color(uint8_t(fx.now >> 9)).scaled(kRoadLevel);   // through the palette in ~2 min
    for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = road;
    if (!cars) return;
    const uint8_t count = uint8_t(4 + fx.intensity * 4u / 255u);
    if (fx.call == 0) for (uint8_t k = 0; k < count; ++k) spawn(fx, cars[k], true);
    Rgb body[2];
    bodies(fx, fx.color(uint8_t(fx.now >> 9)), body);

    for (uint8_t k = 0; k < kMaxCars; ++k) {
        Car& c = cars[k];
        if (k >= count) { c.on = false; continue; }
        if (!c.on) {
            spawn(fx, c, false);
            uint8_t chasers = 0;
            for (uint8_t j = 0; j < count; ++j) chasers += cars[j].on && cars[j].chaser;
            if (mode == kTraffic && chasers == 0 && fx.rng->u8() < 50) {    // about one new car in five
                const int32_t v = fx.rng->range(16 * 256, 24 * 256);
                c.cruise = c.vel = int16_t(c.cruise > 0 ? v : -v);
                c.chaser = true;
                if (c.len < 6) c.len = 6;                               // room for 3 lights, body and tail
            }
        }
        int32_t want = c.cruise;
        if (mode == kTraffic && !c.chaser) {   // follow the nearest car ahead going the same way
            const bool right = c.cruise > 0;
            int32_t gapBest = 0x7FFFFFFF;
            for (uint8_t j = 0; j < count; ++j) {
                const Car& o = cars[j];
                if (j == k || !o.on || (o.cruise > 0) != right) continue;
                const int32_t gap = right ? o.pos - (c.pos + c.len * 256) : c.pos - (o.pos + o.len * 256);
                if (gap >= 0 && gap < gapBest) {
                    gapBest = gap;
                    if (gap < 4 * 256) want = right ? (o.vel < want ? o.vel : want) : (o.vel > want ? o.vel : want);
                    if (gap < 2 * 256) want = right ? (o.vel - 256 < 0 ? 0 : o.vel - 256) : (o.vel + 256 > 0 ? 0 : o.vel + 256);
                }
            }
            const int32_t acc = 12 * 256 * int32_t(fx.dt) / 1000;          // 12 LEDs/s per second
            int32_t v = c.vel;
            const int32_t before = v < 0 ? -v : v;
            v = v < want ? (v + acc > want ? want : v + acc) : (v - acc < want ? want : v - acc);
            const int32_t after = v < 0 ? -v : v;
            c.braking = after < before;
            c.vel = int16_t(v);
        }
        c.pos += int32_t(c.vel) * fx.dt / 1000;
        if ((c.vel > 0 && c.pos > int32_t(fx.n) * 256 + 256) || (c.vel < 0 && c.pos < -(int32_t(c.len) + 1) * 256)) c.on = false;   // gone: next one comes
    }

    if (mode == kBeams) {                // light pools first, so cars draw over them
        for (uint8_t k = 0; k < count; ++k) {
            const Car& c = cars[k];
            if (!c.on) continue;
            const bool right = c.vel > 0;
            const int32_t headQ = right ? c.pos + c.len * 256 : c.pos;          // front edge
            const int32_t tailQ = right ? c.pos : c.pos + c.len * 256;
            for (int32_t d = 0; d < 7 * 256; d += 256) {
                const int32_t x = (right ? headQ + d : headQ - d - 256) + 128;
                const int32_t i = x >> 8;
                if (i < 0 || i >= fx.n) continue;
                fx.px[i].add(Rgb(255, 245, 220).scaled(uint8_t(150 - d * 150 / (7 * 256))));
            }
            for (int32_t d = 0; d < 3 * 256; d += 256) {
                const int32_t i = ((right ? tailQ - d - 256 : tailQ + d) + 128) >> 8;
                if (i < 0 || i >= fx.n) continue;
                fx.px[i].add(Rgb(90, 0, 0).scaled(uint8_t(255 - d * 255 / (3 * 256))));
            }
        }
    }

    static const Rgb kFlash[3] = {Rgb(255, 255, 255), Rgb(0, 0, 255), Rgb(255, 0, 0)};
    const Rgb flash = kFlash[(fx.now / 160u) % 3];
    for (uint8_t pass = 0; pass < 2; ++pass)          // chasers last, so they drive over the others
    for (uint8_t k = 0; k < count; ++k) {   // cars, anti-aliased between LEDs
        const Car& c = cars[k];
        if (!c.on || c.chaser != (pass == 1)) continue;
        const Rgb light = c.chaser ? flash : Rgb(255, 255, 255);
        const int32_t first = (c.pos >> 8) - 1, last = ((c.pos + c.len * 256) >> 8) + 1;
        for (int32_t i = first < 0 ? 0 : first; i <= last && i < fx.n; ++i) {
            const int32_t u = i * 256 - c.pos;              // LED i in car coordinates, 1/256
            const int32_t s = u >> 8;                        // floor
            const uint8_t w = uint8_t(u & 255);
            const Rgb under = fx.px[i];
            const Rgb a = segment(c, s, body[c.rank], under, c.braking, light), b = segment(c, s + 1, body[c.rank], under, c.braking, light);
            fx.px[i] = a.lerp(b, w);
        }
    }
}

}  // namespace

void fxNightRoad(Fx& fx) { nightRoad(fx, kPlain); }
void fxNightRoadTraffic(Fx& fx) { nightRoad(fx, kTraffic); }
void fxNightRoadBeams(Fx& fx) { nightRoad(fx, kBeams); }
