// Woodcock — colour waves that rock like a woodcock walking: half-step forward, half-step back, again,
// then one full step forward and a short rest ("- -  --"). Four variants for the test build;
// each adds ideas to the simple one (designs: chat 2026-11-30). The registry holds at most 64
// effects and this build fills it, so "music" is part of D instead of a fifth variant.
//   A  rhythm + footfall flash on the full step; the palette shifts one notch per full step
//   B  A + footprints: a bright dot stays where a wave crest landed and fades over ~3 s
//   C  A + flock: 2-4 birds along the garland dance the same rhythm, each a little later
//   D  A + footprints + flock + now and then a stop to look around (a quick small wiggle);
//      with sound the full step lands on the music beat and the tempo follows it
// Speed = tempo. Effect = step size (2..12 LEDs).
#include "fx/fx.h"

using namespace m8;

namespace {

enum : uint8_t { kAccent = 1, kPrints = 2, kFlock = 4, kSurprise = 8, kMusic = 16 };

constexpr uint16_t kUnitMs = 220;         // one beat of the dance at the base tempo
constexpr uint32_t kCycle = 8u << 8;      // dance clock ticks per cycle (8 beats, 256 ticks each)
constexpr uint32_t kStepAt = 4u << 8;     // full step starts (beats 4-5)
constexpr uint32_t kLandAt = 6u << 8;     // full step lands; beats 6-7 rest
constexpr uint8_t kMarch = 24;            // palette shift per full step

struct State {
    uint64_t clock;      // dance clock, ticks << 8 (stops during a surprise or while waiting for a beat)
    uint32_t surpAt, surpStart;
    uint32_t lastBeat, waitFrom;
    uint16_t beatMs, seq;
    bool surp, waiting, armed;
};

// dance position at ticks t, in 1/16 LED; s = full step in 1/16 LED
int32_t offsetAt(uint32_t t, int32_t s) {
    const uint32_t c = t / kCycle, pos = t % kCycle;
    const int32_t h = s / 2;
    const uint8_t f = uint8_t(pos & 255);
    int32_t loc;
    switch (pos >> 8) {
    case 0: case 2: loc = h * ease8InOutCubic(f) / 255; break;
    case 1: case 3: loc = h - h * ease8InOutCubic(f) / 255; break;
    case 4: case 5: loc = s * ease8InOutCubic(uint8_t((pos - kStepAt) >> 1)) / 255; break;
    default: loc = s;
    }
    return int32_t(c) * s + loc;
}

// palette shift: one notch per full step, eased during the step itself
uint8_t marchAt(uint32_t t) {
    const uint32_t c = t / kCycle, pos = t % kCycle;
    uint32_t m = c * kMarch;
    if (pos >= kLandAt) m += kMarch;
    else if (pos >= kStepAt) m += kMarch * ease8InOutCubic(uint8_t((pos - kStepAt) >> 1)) / 255u;
    return uint8_t(m);
}

// footfall flash: 255 at landing, gone one beat later
uint8_t accentAt(uint32_t t) {
    const uint32_t pos = t % kCycle;
    return pos >= kLandAt && pos < kLandAt + 256 ? uint8_t(255 - (pos - kLandAt)) : 0;
}

// flock: how many ticks each LED lags behind the first bird; flat inside a bird, short ramps between
uint32_t lagAt(uint16_t i, uint16_t n, uint8_t birds) {
    const uint32_t u = uint32_t(i) * birds * 256u / n, k = u >> 8, f = u & 255;
    const uint32_t ramp = f < 216 ? 0 : ease8InOutCubic(uint8_t((f - 216) * 255u / 39u));
    return (k * 256u + ramp) * 3u / 2u;    // 1.5 beats per bird
}

Rgb brighter(const Rgb& a, const Rgb& b) {
    return Rgb(a.r > b.r ? a.r : b.r, a.g > b.g ? a.g : b.g, a.b > b.b ? a.b : b.b);
}

void woodcock(Fx& fx, uint8_t opts) {
    State* s = fx.alloc<State>();
    uint8_t* fp = (opts & kPrints) ? fx.alloc<uint8_t>(fx.n) : nullptr;
    if (!s || ((opts & kPrints) && !fp)) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    if (fx.call == 0) {
        s->clock = uint64_t(kCycle * 4) << 8;   // start a few cycles in, so flock lags stay positive
        s->surpAt = fx.now + fx.rng->range(8000, 16000);
        s->beatMs = 2 * kUnitMs;
    }

    // ---- tempo: own beat, or the music's when it plays
    uint16_t unit = kUnitMs;
    const bool music = (opts & kMusic) && fx.audio && fx.audio->active;
    if (music) {
        const AudioFrame& a = *fx.audio;
        if (uint16_t(a.seq) != s->seq) {
            s->seq = uint16_t(a.seq);
            if (a.peak) {
                const uint32_t iv = fx.now - s->lastBeat;
                s->lastBeat = fx.now;
                if (iv > 250 && iv < 1500) s->beatMs = uint16_t((s->beatMs * 3u + iv) / 4u);
                if (s->waiting) { s->waiting = false; s->armed = true; }
            }
        }
        unit = uint16_t(s->beatMs / 2);
        if (unit < 110) unit = 110;
        if (unit > 400) unit = 400;
    } else if (s->waiting) {
        s->waiting = false; s->armed = true;
    }

    // ---- surprise: stop and look around for a moment
    int32_t wiggle = 0;
    const int32_t step = int32_t(2 + fx.intensity * 10u / 255u) * 16;
    if (opts & kSurprise) {
        if (!s->surp && int32_t(fx.now - s->surpAt) >= 0 && (s->clock >> 8) % kCycle >= kLandAt) {
            s->surp = true; s->surpStart = fx.now;
        }
        if (s->surp) {
            const uint32_t el = fx.now - s->surpStart;
            if (el >= 6u * kUnitMs) {
                s->surp = false;
                s->surpAt = fx.now + fx.rng->range(20000, 40000);
            } else {
                const uint8_t env = sin8(uint8_t(el * 128u / (6u * kUnitMs)));        // swell in and out
                const int32_t w = int32_t(sin8(uint8_t(el * 256u / 160u))) - 128;     // ~6 wiggles a second
                wiggle = w * (step / 5) / 128 * env / 255;
            }
        }
    }

    // ---- advance the dance clock
    if (!s->surp && !s->waiting) {
        const uint64_t before = s->clock >> 8;
        s->clock += (uint64_t(fx.dt) << 16) / unit;
        const uint64_t after = s->clock >> 8;
        const uint32_t pb = uint32_t(before % kCycle);
        if (pb < kStepAt && !s->waiting) s->armed = false;
        if (music && !s->armed && pb < kStepAt && (after - before + pb) >= kStepAt) {
            s->clock = (before - pb + kStepAt) << 8;      // hold at the start of the full step
            s->waiting = true; s->waitFrom = fx.now;
        }
    }
    if (s->waiting && fx.now - s->waitFrom > 2u * unit) { s->waiting = false; s->armed = true; }

    // ---- draw
    const uint32_t t0 = uint32_t(s->clock >> 8);
    const uint8_t birds = uint8_t((opts & kFlock) ? (fx.n / 40 < 2 ? 2 : fx.n / 40 > 4 ? 4 : fx.n / 40) : 1);
    if (fp) {
        const uint8_t dec = uint8_t(1 + fx.dt * 255u / 3000u);
        for (uint16_t i = 0; i < fx.n; ++i) fp[i] = fp[i] > dec ? fp[i] - dec : 0;
    }
    uint32_t lastLag = ~0u;
    int32_t off = 0; uint8_t march = 0, acc = 0; uint32_t t = 0;
    for (uint16_t i = 0; i < fx.n; ++i) {
        const uint32_t lag = birds > 1 ? lagAt(i, fx.n, birds) : 0;
        if (lag != lastLag) {
            lastLag = lag; t = t0 - lag;
            off = offsetAt(t, step) + wiggle; march = marchAt(t); acc = (opts & kAccent) ? accentAt(t) : 0;
        }
        const int32_t x = int32_t(i) * 16 - off;                  // 1/16 LED, in the dancer's frame
        const uint8_t wave = uint8_t(x >> 1);                      // one crest every 32 LEDs
        const uint8_t bri = uint8_t(70 + scale8(cubicwave8(wave), 185));
        const Rgb c = fx.color(uint8_t((x >> 2) + march));
        Rgb p = c.scaled(bri);
        if (acc) p.add(c.scaled(scale8(acc, 150)));
        if (fp) {
            // a crest that just landed leaves a footprint
            const uint32_t pos = t % kCycle;
            if (pos >= kLandAt && pos < kLandAt + 24 && uint8_t(wave - 120) < 16) fp[i] = 255;
            if (fp[i]) p = brighter(p, c.maxBright().lerp(Rgb(255, 255, 255), 70).scaled(fp[i]));
        }
        fx.px[i] = p;
    }
}

}  // namespace

void fxWoodcockA(Fx& fx) { woodcock(fx, kAccent); }
void fxWoodcockB(Fx& fx) { woodcock(fx, kAccent | kPrints); }
void fxWoodcockC(Fx& fx) { woodcock(fx, kAccent | kFlock); }
void fxWoodcockD(Fx& fx) { woodcock(fx, kAccent | kPrints | kFlock | kSurprise | kMusic); }
