// Night Road — the whole garland is the road: one palette colour at about 30 % brightness that slowly
// turns through the palette. 4-8 cars drive along it both ways at different speeds: a white headlight
// in front, a red tail light behind, and between them a body in the palette colour that stands out
// most from the road (idea: chat 2026-12-01). Cars move smoothly between LEDs.
// Speed = how fast everything moves. Effect = traffic (4..8 cars).
//   Night Road             cars pass through each other
//   Night Road Traffic     a car that catches up with a slower one brakes and follows it, and its tail
//                          light flares while it brakes; oncoming cars still pass through. Now and then a
//                          fast car with a white-blue-red flashing light (its front 3 LEDs) comes and overtakes everyone;
//                          cars in front of it slow down to let it pass. Now and then a long slow truck with amber
//                          marker lights holds up a queue. In the middle a traffic light turns green, yellow, red:
//                          on red both directions stop before it (the flashing car ignores it). Real night: the
//                          road is black. A car, front to back: 2 soft white LEDs (its lights on the road ahead),
//                          1 bright white headlight, 5-7 body LEDs in its own palette colour (a bit darker than the
//                          headlight, never a pale colour), 1 bright red tail light. A truck is the same, with a
//                          12-16 LED body where every 3rd LED is tinted orange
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
    uint8_t hue;      // Traffic: body colour, palette position
    bool braking, on;
    bool chaser;      // Traffic: never brakes for others, overtakes; flashing headlight
    bool truck;       // Traffic: long and slow, amber marker lights
};

void spawn(Fx& fx, Car& c, bool anywhere) {
    const bool right = fx.rng->u8() & 1;
    const int32_t v = fx.rng->range(4 * 256, 18 * 256);       // 4..18 LEDs per second
    c.cruise = c.vel = int16_t(right ? v : -v);
    c.len = uint8_t(fx.rng->range(4, 11));
    c.rank = uint8_t(fx.rng->u8() & 1);
    c.hue = fx.rng->u8();
    c.braking = false;
    c.chaser = false;
    c.truck = false;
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
Rgb segment(const Car& c, int32_t k, const Rgb& body, const Rgb& under, bool flare, const Rgb& light, bool night) {
    if (k < 0 || k >= c.len) return under;
    const bool right = c.vel > 0 || (c.vel == 0 && c.cruise > 0);
    const int32_t head = right ? c.len - 1 : 0, tail = right ? 0 : c.len - 1;
    if (night) {   // 2 soft lights on the road, headlight, body, red tail
        const int32_t fromHead = right ? head - k : k - head;
        if (fromHead < 2) return Rgb(255, 255, 255).scaled(30);
        if (fromHead == 2 || (c.chaser && fromHead <= 4)) return light;   // flashing car: headlight + next 2 LEDs flash
        if (k == tail) return flare ? Rgb(255, 0, 0) : Rgb(200, 0, 0);
        const Rgb b = body.scaled(190);
        if (c.truck && fromHead % 3 == 0) return b.lerp(Rgb(255, 100, 0), 150);   // every 3rd LED orange-tinted
        return b;
    }
    if (k == head || (c.chaser && (right ? k >= head - 2 : k <= head + 2))) return light;   // chaser: 3 flashing LEDs
    if (k == tail) return flare ? Rgb(255, 0, 0) : Rgb(170, 0, 0);
    if (c.truck) return k % 3 == 1 ? Rgb(255, 110, 0) : body.scaled(120);   // amber marker every 3rd LED
    return body.scaled(210);
}

// fastest speed (1/256 LED/s) that can still stop within d (1/256 LED), braking at 16 LEDs/s per second
int32_t stopSpeed(int32_t d) {
    if (d <= 0) return 0;
    uint32_t x = uint32_t(2 * 16 * 256) * uint32_t(d), r = 0, bit = 1u << 30;
    while (bit > x) bit >>= 2;
    while (bit) { if (x >= r + bit) { x -= r + bit; r = (r >> 1) + bit; } else r >>= 1; bit >>= 2; }
    return int32_t(r);
}

struct Light {
    uint32_t until;   // fx.now when the current colour ends
    uint8_t phase;    // 0 green, 1 yellow, 2 red
};

void nightRoad(Fx& fx, uint8_t mode) {
    Car* cars = fx.alloc<Car>(kMaxCars);
    Light* light = mode == kTraffic ? fx.alloc<Light>() : nullptr;
    const Rgb road = mode == kTraffic ? Rgb(0, 0, 0) : fx.color(uint8_t(fx.now >> 9)).scaled(kRoadLevel);   // through the palette in ~2 min
    for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = road;
    if (!cars || (mode == kTraffic && !light)) return;
    const uint8_t count = uint8_t(4 + fx.intensity * 4u / 255u);
    if (fx.call == 0) for (uint8_t k = 0; k < count; ++k) {
        spawn(fx, cars[k], true);
        if (mode == kTraffic) cars[k].len = uint8_t(4 + fx.rng->range(5, 8));
    }
    const int32_t lightAt = fx.n / 2;
    if (light) {
        if (fx.call == 0) { light->phase = 0; light->until = fx.now + 8000; }
        if (int32_t(fx.now - light->until) >= 0) {
            light->phase = uint8_t((light->phase + 1) % 3);
            light->until = fx.now + (light->phase == 0 ? fx.rng->range(10000, 15000) : light->phase == 1 ? 2000 : fx.rng->range(6000, 9000));
        }
    }
    Rgb body[2];
    bodies(fx, fx.color(uint8_t(fx.now >> 9)), body);

    for (uint8_t k = 0; k < kMaxCars; ++k) {
        Car& c = cars[k];
        if (k >= count) { c.on = false; continue; }
        if (!c.on) {
            spawn(fx, c, false);
            if (mode == kTraffic) {
                c.len = uint8_t(4 + fx.rng->range(5, 8));                       // 2 soft lights, headlight, body 5-7, tail
                for (uint8_t t = 0; t < 8; ++t) {                               // skip pale palette colours
                    const Rgb pc = fx.color(c.hue).maxBright();
                    if (pc.r < 120 || pc.g < 120 || pc.b < 120) break;
                    c.hue = fx.rng->u8();
                }
                c.pos = c.cruise > 0 ? -(c.len + 1) * 256 : (int32_t(fx.n) + 1) * 256;
            }
            uint8_t chasers = 0;
            for (uint8_t j = 0; j < count; ++j) chasers += cars[j].on && cars[j].chaser;
            uint8_t trucks = 0;
            for (uint8_t j = 0; j < count; ++j) trucks += cars[j].on && cars[j].truck;
            const uint8_t roll = fx.rng->u8();
            if (mode == kTraffic && chasers == 0 && roll < 50) {           // about one new car in five
                const int32_t v = fx.rng->range(16 * 256, 24 * 256);
                c.cruise = c.vel = int16_t(c.cruise > 0 ? v : -v);
                c.chaser = true;
            } else if (mode == kTraffic && trucks == 0 && roll >= 50 && roll < 95) {   // about one in six
                const int32_t v = fx.rng->range(6 * 256, 10 * 256);         // slower than most cars
                c.cruise = c.vel = int16_t(c.cruise > 0 ? v : -v);
                c.truck = true;
                c.len = uint8_t(4 + fx.rng->range(12, 17));
                c.pos = c.cruise > 0 ? -(c.len + 1) * 256 : (int32_t(fx.n) + 1) * 256;
            }
            if (mode == kTraffic && !c.chaser) {      // entrance blocked by a queue: try again next frame
                const bool right = c.cruise > 0;
                for (uint8_t j = 0; j < count && c.on; ++j) {
                    const Car& o = cars[j];
                    if (j == k || !o.on || (o.cruise > 0) != right) continue;
                    const int32_t gap = right ? o.pos - (c.pos + c.len * 256) : c.pos - (o.pos + o.len * 256);
                    if (gap > -int32_t(o.len + c.len) * 256 && gap < 2 * 256 + c.vel * c.vel / (2 * 16 * 256)) c.on = false;
                }
                if (!c.on) continue;
            }
        }
        if (mode == kTraffic && !c.chaser) {
            const bool right = c.cruise > 0;
            const int32_t front = right ? c.pos + c.len * 256 : c.pos, rear = right ? c.pos : c.pos + c.len * 256;
            int32_t want = right ? c.cruise : -c.cruise;                // speeds as magnitudes from here
            for (uint8_t j = 0; j < count; ++j) {
                const Car& o = cars[j];
                if (j == k || !o.on || (o.cruise > 0) != right) continue;
                const int32_t ov = o.vel < 0 ? -o.vel : o.vel;
                if (o.chaser) {                 // make way: a flashing car close behind or alongside
                    const int32_t oFront = right ? o.pos + o.len * 256 : o.pos;
                    const int32_t behind = right ? rear - oFront : oFront - rear;
                    const int32_t ahead = right ? front - oFront : oFront - front;
                    if (behind < 8 * 256 && ahead > 0 && want > 2 * 256) want = 2 * 256;
                    continue;
                }
                const int32_t gap = right ? o.pos - front : front - (o.pos + o.len * 256);
                if (gap >= 0) {                 // follow: never closer than 1.5 LEDs
                    const int32_t cap = ov + stopSpeed(gap - 384);
                    if (cap < want) want = cap;
                }
            }
            if (light && light->phase != 0) {   // stop before the light (one LED gap)
                const int32_t line = right ? (lightAt - 1) * 256 : (lightAt + 2) * 256;
                const int32_t dist = right ? line - front : front - line;
                const int32_t speed = c.vel < 0 ? -c.vel : c.vel;
                const bool canStop = speed * speed / (2 * 16 * 256) <= dist + 256;
                if (dist >= -128 && (light->phase == 2 || canStop)) {
                    const int32_t cap = stopSpeed(dist);
                    if (cap < want) want = cap;
                }
            }
            const int32_t up = 12 * 256 * int32_t(fx.dt) / 1000, down = 24 * 256 * int32_t(fx.dt) / 1000;
            int32_t v = c.vel < 0 ? -c.vel : c.vel;
            const int32_t before = v;
            v = v < want ? (v + up > want ? want : v + up) : (v - down < want ? want : v - down);
            c.braking = v < before;
            c.vel = int16_t(right ? v : -v);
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
        const Rgb paint = mode == kTraffic ? fx.color(c.hue).maxBright() : body[c.rank];   // body colour, dimmed in segment()
        const int32_t first = (c.pos >> 8) - 1, last = ((c.pos + c.len * 256) >> 8) + 1;
        for (int32_t i = first < 0 ? 0 : first; i <= last && i < fx.n; ++i) {
            const int32_t u = i * 256 - c.pos;              // LED i in car coordinates, 1/256
            const int32_t s = u >> 8;                        // floor
            const uint8_t w = uint8_t(u & 255);
            const Rgb under = fx.px[i];
            const Rgb a = segment(c, s, paint, under, c.braking, light, mode == kTraffic), b = segment(c, s + 1, paint, under, c.braking, light, mode == kTraffic);
            fx.px[i] = a.lerp(b, w);
        }
    }
    if (light) {
        static const Rgb kLight[3] = {Rgb(0, 255, 40), Rgb(255, 150, 0), Rgb(255, 0, 0)};
        fx.px[lightAt] = kLight[light->phase];
    }
}

}  // namespace

void fxNightRoad(Fx& fx) { nightRoad(fx, kPlain); }
void fxNightRoadTraffic(Fx& fx) { nightRoad(fx, kTraffic); }
void fxNightRoadBeams(Fx& fx) { nightRoad(fx, kBeams); }
