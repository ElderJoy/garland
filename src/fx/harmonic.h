// Harmonic engine: one renderer for every effect built from periodic waves (docs/15_harmonic_engine.md).
//
// A preset describes an effect as numbers; harm::run(fx, preset) draws it. Each layer has
//   * a colour field: up to two waves along the strip (averaged), mapped onto the palette, the hue wheel,
//     a 16-colour table or hard/soft bands of the palette's clean colours;
//   * a brightness field: one more wave between lo and hi, or the colour index itself (coupled),
//     cut by a threshold; or, for a spot layer, 1..8 dots whose position is that wave of time;
// layers blend (over, average, add, brighter), then an optional white highlight, tint, floor,
// raw-colour correction, mirror and a temporal mode: plain, smoothing toward the new frame, or a trail.
//
// Every number is a Prm: fixed, random once per start, or a sine between lo and hi.
//
// Time beyond the sines: a layer can show only in random events (lightning, a shooting star, a gust), each
// event drawing its random numbers anew; and suite() plays several presets in turn with cross-fades.
// A preset with no motion at all (every speed 0, no sine, no event) tells the scene it is still: drawn once.
#pragma once

#include "fx/fx.h"

namespace harm {

enum Shape : uint8_t { kNone, kSine, kSin2, kTri, kCubic, kSaw, kSawDn, kSquare, kHeart };
enum ColMode : uint8_t { kPal, kBands, kHue, kP16 };
enum Blend : uint8_t { kOver, kAvg, kAdd, kMax };
enum Temporal : uint8_t { kPlain, kSmooth, kTrail };

// One number. bpm 0: fixed at lo. bpm 0xFF00 + slot: random in lo..hi once per start; params that share a
// slot share the same draw (so two of them stay proportional). Other bpm: a sine from lo to hi at that rate,
// in FastLED beatsin88 units (period = 60000 * 256 / bpm ms).
struct Prm {
    int16_t lo = 0, hi = 0;
    uint16_t bpm = 0;
};
constexpr Prm K(int16_t v) { return Prm{v, v, 0}; }
constexpr Prm R(int16_t lo, int16_t hi, uint8_t slot) { return Prm{lo, hi, uint16_t(0xFF00u + slot)}; }
constexpr Prm S(int16_t lo, int16_t hi, uint16_t bpm) { return Prm{lo, hi, bpm}; }

// Wave flags
enum : uint8_t {
    kStrip = 1,      // step = repeats per strip x 256 (else phase per LED, 65536 = one cycle)
    kLedSpeed = 2,   // speed = LEDs per 100 s (else phase per ms x 16)
    kLock = 4,       // brightness rides the colour flow: its speed follows colour wave 0's LED speed
    kRandSign = 8,   // the speed's sign is random per start
    kLen = 16,       // step is a cycle length instead: LEDs, or with kStrip strips x 256 (random lengths stay uniform)
    kWhole = 32,     // bands: round the cycle down to whole LEDs per band (blocks of equal width that step together)
};

struct Wave {
    uint8_t shape = kNone, flags = 0;
    Prm step, speed, offset;
    int16_t warpAmp = 0;     // spatial FM: the step varies by +-warpAmp along the strip ...
    uint16_t warpStep = 0;   // ... as a sine advancing warpStep per LED ...
    int16_t warpSpeed = 0;   // ... drifting warpSpeed x 16 per ms
};

// Layer flags
enum : uint8_t {
    lSpot = 1,         // dots: the brightness wave is their position over time, arg their width (LEDs x 256)
    lRandDir = 2,      // the whole layer runs reversed on a random half of starts
    lCoupled = 4,      // brightness = colour index (dark troughs where the palette index is low)
    lBrightOnly = 8,   // brightness wave only on bright palettes (else full brightness)
    lBandsB = 16,      // bands: one clean colour per brightness-wave cycle (each comet or wave its own colour)
    lStretch = 32,     // the threshold keeps full brightness: what is left above thr is stretched back to 0..255
    lFlash = 64,       // events: full brightness at once, then a quadratic fall (else a smooth swell in and out)
    lGrow = 128,       // events: the threshold opens from 255 down to thr, so the lit part grows from its peak (a drop, a bloom)
};
// Limits (no preset hits them; check before writing one that would):
//  * lRandDir reverses the colour and brightness waves but not a colour wave's warp, so a reversed warped layer is
//    not the mirror image of the forward one;
//  * dots use only hi: lo, thr and lRandDir do nothing on a spot layer;
//  * arg is shared: the kSquare duty, the kHeart decay and the dot width are one number per layer.

struct Layer {
    uint8_t flags = 0, mode = kPal;
    uint8_t cap = 0;           // bands: how many clean colours (0 = all)
    uint8_t bandsChance = 0;   // x/256 of starts use bands in place of the smooth palette
    uint8_t spots = 1, spotDiv = 1;   // dot k moves at speed x (spotDiv + k) / spotDiv
    uint16_t imax = 256;       // colour index range: wave 0..max maps to palette 0..imax
    int16_t spotHue = 0;       // colour phase added per dot
    const uint32_t* p16 = nullptr;   // kP16: 16 colours 0xRRGGBB in PROGMEM
    Wave c[2], b;
    Prm arg, lo, hi = K(255), thr, edge, sat = K(255);
    // random events: the layer shows only now and then, evLen ms each, evGapMin..evGapMax s apart (0 = always).
    // Each event draws the layer's R() numbers anew (a new place, colour or size) and restarts its dots.
    uint8_t evGapMin = 0, evGapMax = 0;
    uint16_t evLen = 0;
};

// Param ids, for the effect slider's mask
enum : uint8_t { pC0Step, pC0Speed, pC0Off, pC1Step, pC1Speed, pC1Off, pBStep, pBSpeed, pBOff, pArg, pLo, pHi, pThr, pEdge, pSat, pTVal, pHiThr };
constexpr uint32_t M(uint8_t id) { return 1u << id; }

// Effect-slider scaling flags: f = (ixRev ? 256 - ix : ix) + ixA; value x f / f(128), or (ixInv) x f(128) / f
enum : uint8_t { ixRev = 1, ixInv = 2 };
// Preset flags
enum : uint8_t { fUngamma = 1, fMirror = 2 };

struct Preset {
    const Layer* layers = nullptr;   // PROGMEM
    uint8_t count = 1, blend = kOver, temporal = kPlain, flags = 0;
    Prm tval;                        // smoothing weight 0..255, or trail half-life ms
    uint32_t ixMask = 0;
    int16_t ixA = 0;
    uint8_t ixFlags = 0;
    Rgb back, tint, floor, hiTint;   // tint 0,0,0 = none; hiTint 0,0,0 = no highlight
    Prm hiThr;                       // highlight threshold on the mean of r, g, b ...
    uint8_t hiAmp = 0;               // ... plus a ripple of this height ...
    uint16_t hiStep = 0;             // ... phase per LED ...
    int16_t hiSpeed = 0;             // ... x 16 per ms
};

constexpr uint8_t kMaxLayers = 4, kMaxSpots = 8;

// p (and its layers) live in PROGMEM
void run(Fx& fx, const Preset* p);

// One act of a suite: a preset shown for sec seconds of effect time.
struct Act {
    const Preset* p;
    uint16_t sec;
};
// Plays the acts in order (PROGMEM), cross-fading fadeMs into the next; the last returns to the first.
void suite(Fx& fx, const Act* acts, uint8_t count, uint16_t fadeMs);

}  // namespace harm
