// Batch 2, the rest: Heartbeat, Larson Scanner, Dancing Shadows, Halloween Eyes.
#include "fx/fx.h"

// From WLED v0.14.4 mode_heartbeat (MIT): lub-dub pulse of the palette along the strip.
// Intensity = how fast each beat fades.
void fxHeartbeat(Fx& fx) {
    const uint32_t msPerBeat = 60000u / 56u;                         // WLED speed 128: 40 + (128 >> 3) bpm
    const uint32_t second = msPerBeat / 3;
    for (uint16_t k = fx.steps(24); k; --k)
        fx.aux1 = uint16_t(uint32_t(fx.aux1) * 2042u / (2048u + fx.intensity));
    const uint32_t since = fx.now - fx.step;
    if (since > second && !fx.aux0) { fx.aux1 = 0xFFFF; fx.aux0 = 1; }
    if (since > msPerBeat) { fx.aux1 = 0xFFFF; fx.aux0 = 0; fx.step = fx.now; }
    const uint8_t bri = uint8_t(fx.aux1 >> 8);
    for (uint16_t i = 0; i < fx.n; ++i)
        fx.px[i] = fx.color(uint8_t(uint32_t(i) * 256u / fx.n)).scaled(bri);
}

// From WLED v0.14.4 mode_larson_scanner "Scanner" (K.I.T.T., MIT): a dot sweeps back and forth
// leaving a fading trail. Intensity = fade rate (higher = shorter trail).
void fxLarson(Fx& fx) {
    const uint16_t n = fx.n;
    if (n < 2) { m8::fill(fx.px, n, fx.color(0)); return; }
    const uint16_t counter = uint16_t(fx.now * 40u);                 // WLED speed 128: (128 >> 2) + 8
    const uint16_t index = uint16_t((uint32_t(counter) * n) >> 16);
    const uint8_t r = uint8_t((255 - fx.intensity) >> 1);            // WLED fade_out(): step = 1/(r+1)
    const uint32_t amountQ8 = 65536u / (r + 1u);                     // dithered, so the trail changes smoothly
    for (uint16_t k = fx.steps(24); k; --k) {
        const uint32_t a = (amountQ8 + fx.rnd(256)) >> 8;
        m8::fadeToBlackBy(fx.px, n, uint8_t(a > 255 ? 255 : a));
    }
    if (fx.step > index && fx.step - index > n / 2u) fx.aux0 = !fx.aux0;
    for (uint32_t i = fx.step; i < index; ++i) {
        const uint16_t j = uint16_t(fx.aux0 ? i : n - 1 - i);
        fx.px[j] = fx.color(uint8_t(uint32_t(j) * 256u / n));
    }
    fx.step = index;
}

// From WLED v0.14.4 mode_dancing_shadows (Steve Pomeroy @xxv, MIT), floats replaced by fixed
// point: spotlights of several shapes drift across and overlap. Intensity = number of spotlights.
namespace {
struct Spot {
    int32_t pos;       // Q16 pixels
    int32_t speed;     // Q16 pixels per ms, signed
    uint8_t color, width, type;
};
enum : uint8_t { kSolid, kGradient, k2xGradient, k2xDot, k3xDot, k4xDot, kSpotTypes };

void spotInit(Fx& fx, Spot& s, bool first) {
    const uint16_t n = fx.n;
    s.color = fx.rng->u8();
    s.width = uint8_t(fx.rng->range(1, 10));
    // WLED: 1/random(4..50) px/ms × (1 + speed)/100 at speed 128
    s.speed = int32_t(65536 / fx.rng->range(4, 50)) * 129 / 100;
    if (first) {
        s.pos = int32_t(fx.rnd(n)) << 16;
        if (fx.rng->coin()) s.speed = -s.speed;
    } else if (fx.rng->coin()) {
        s.pos = int32_t(n + s.width) << 16;
        s.speed = -s.speed;
    } else {
        s.pos = -(int32_t(s.width) << 16);
    }
    s.type = uint8_t(fx.rnd(kSpotTypes));
}
}  // namespace

void fxDancingShadows(Fx& fx) {
    const uint16_t n = fx.n;
    const uint8_t maxSpots = 32;
    Spot* spots = fx.alloc<Spot>(maxSpots);
    if (!spots) { m8::fill(fx.px, n, fx.color(0)); return; }
    const uint8_t count = uint8_t(2 + (uint32_t(fx.intensity) * (maxSpots - 2) + 127) / 255);
    const bool init = fx.aux0 != count;
    fx.aux0 = count;

    m8::fill(fx.px, n, Rgb());
    for (uint8_t i = 0; i < count; ++i) {
        Spot& s = spots[i];
        bool respawn = false;
        if (!init) {
            s.pos += s.speed * fx.dt;
            const int32_t p = s.pos >> 16;
            respawn = (s.speed > 0 && p > int32_t(n) + 2) || (s.speed < 0 && p < -(int32_t(s.width) + 2));
        }
        if (init || respawn) spotInit(fx, s, init);

        const Rgb c = fx.color(s.color);
        const int32_t start = s.pos >> 16;
        const uint8_t w = s.width;
        auto blend = [&](int32_t at, uint8_t amt) {
            if (at >= 0 && at < int32_t(n)) fx.px[at] = fx.px[at].lerp(c, amt);
        };
        if (w <= 1) { blend(start, 128); continue; }
        uint8_t stride = 1;
        switch (s.type) {
            case kGradient:
            case k2xGradient:
                for (uint8_t j = 0; j < w; ++j) {
                    uint8_t m = uint8_t(uint16_t(j) * 255u / (w - 1));
                    if (s.type == k2xGradient) m = uint8_t(m * 2);
                    blend(start + j, m8::cubicwave8(m));
                }
                continue;
            case k2xDot: stride = 2; break;
            case k3xDot: stride = 3; break;
            case k4xDot: stride = 4; break;
            default: break;
        }
        for (uint8_t j = 0; j < w; j = uint8_t(j + stride)) blend(start + j, 128);
    }
}

// From WLED v0.14.4 mode_halloween_eyes (after tweaking4all, MIT): a pair of eyes opens at a
// random place, fades out, stays dark a while. Intensity = how long the eyes stay visible.
void fxHalloweenEyes(Fx& fx) {
    struct Eyes { uint32_t start; uint16_t dur; uint16_t pos; uint8_t state; uint8_t color; };
    const uint16_t n = fx.n;
    const uint16_t space = uint16_t((n >> 5) > 2 ? (n >> 5) : 2);
    const uint16_t width = uint16_t(space / 2);
    const uint16_t len = uint16_t(2 * width + space);
    if (len >= n) { m8::fill(fx.px, n, fx.color(0)); return; }
    Eyes* e = fx.alloc<Eyes>();
    if (!e) { m8::fill(fx.px, n, fx.color(0)); return; }

    m8::fill(fx.px, n, Rgb());
    if (e->dur == 0) e->dur = 2000;
    if (e->state == 0) {                                             // spawn
        e->pos = uint16_t(fx.rng->range(0, int32_t(n) - len - 1));
        e->color = fx.rng->u8();
        e->state = 1;
    }
    if (e->state < 2) {                                              // eyes on, fading
        uint32_t stage = (fx.now - e->start) * 255u / e->dur;
        if (stage > 255) stage = 255;
        const Rgb c = fx.color(e->color).lerp(Rgb(), uint8_t(stage));
        const uint16_t second = uint16_t(e->pos + width + space);
        for (uint16_t i = 0; i < width; ++i) {
            fx.px[e->pos + i] = c;
            fx.px[second + i] = c;
        }
    }
    if (fx.now - e->start > e->dur) {
        if (++e->state > 2) e->state = 0;
        if (e->state < 2) {
            e->dur = uint16_t(100 + fx.intensity * 10u);
        } else {
            const uint16_t off = 1280;                               // WLED speed 128: (256 - 128) * 10
            e->dur = uint16_t(off + fx.rnd(off));
        }
        e->start = fx.now;
    }
    fx.busy = e->state < 2;                                          // let rotation wait for the eyes to close
}
