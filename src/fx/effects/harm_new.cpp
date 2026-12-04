// New effects on the harmonic engine (fx/harmonic.h), proposed in docs/17_harmonic_new_effects.md.
// Units as in harm_presets.cpp:
//   step  = phase per LED (65536 = one cycle), or kStrip: repeats per strip x 256, kLen: a length instead
//   speed = phase per ms x 16 (1049 = one cycle per second), or kLedSpeed: LEDs per 100 s
//   sine bpm = beatsin88 units: period = 15360 / bpm seconds
#include "fx/harmonic.h"

using namespace harm;

namespace {

// ---- still

// Still Gradient: the palette laid along the strip, not moving. Effect: how many palettes per strip.
const Layer kStillGradL[] PROGMEM = {{.c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256)}}}};
const Preset kStillGrad PROGMEM = {.layers = kStillGradL, .ixMask = M(pC0Step), .ixA = 32};

// Bulb String: every LED one clean palette colour in turn, like an old string of coloured bulbs.
// Effect: how many LEDs share one colour (1 at the left end).
const Layer kBulbsL[] PROGMEM = {{.mode = kBands,
    .c = {Wave{.shape = kSaw, .flags = kWhole, .step = K(16384)}}}};
const Preset kBulbs PROGMEM = {.layers = kBulbsL, .ixMask = M(pC0Step), .ixA = 16, .ixFlags = ixRev};

// Ember Glow: the whole strip one colour, breathing slowly (6..9 s, the breath itself drifts over 7 min)
// while the colour walks the palette in about 4 minutes. Effect: breath depth.
const Layer kEmberL[] PROGMEM = {{
    .c = {Wave{.shape = kSaw, .speed = K(16)}},
    .b = {.shape = kSine, .speed = S(200, 320, 37)},
    .lo = K(110)}};
const Preset kEmber PROGMEM = {.layers = kEmberL, .ixMask = M(pLo), .ixFlags = ixRev};

// ---- long and slow

// Slow Tide: one palette spread over 2..5 strip lengths, drifting 3..7 LEDs/s, random direction.
// Effect: length.
const Layer kTideL[] PROGMEM = {{.flags = lRandDir,
    .c = {Wave{.shape = kSaw, .flags = kStrip | kLedSpeed | kLen, .step = R(512, 1280, 1), .speed = R(1200, 2400, 2)}}}};
const Preset kTide PROGMEM = {.layers = kTideL, .ixMask = M(pC0Step), .ixA = 64};

// Deep Swell: the palette there and back over 3 strips drifts one way; a light swell 1.5 strips long rolls
// the other way through it. Effect: length of both.
const Layer kSwellL[] PROGMEM = {{
    .c = {Wave{.shape = kTri, .flags = kStrip | kLedSpeed | kLen, .step = K(768), .speed = K(1300)}},
    .b = {.shape = kSine, .flags = kStrip | kLedSpeed | kLen, .step = K(384), .speed = K(-2200)},
    .lo = K(70)}};
const Preset kSwell PROGMEM = {.layers = kSwellL, .ixMask = M(pC0Step) | M(pBStep), .ixA = 64};

// Sway: the palette once along the strip, swaying back and forth like seaweed (15 s), never drifting off.
// Effect: palettes per strip.
const Layer kSwayL[] PROGMEM = {{
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .offset = S(-20000, 20000, 1024)}}}};
const Preset kSway PROGMEM = {.layers = kSwayL, .ixMask = M(pC0Step), .ixA = 32};

// Day and Night: a 4-strip palette there and back, crossing in ~2 min, under a "sun" 2 strips long that
// rises and sets along the strip over ~70 s. Made to run for hours.
const Layer kDayNightL[] PROGMEM = {{
    .c = {Wave{.shape = kTri, .flags = kStrip | kLen, .step = K(1024), .speed = K(40)}},
    .b = {.shape = kSine, .flags = kStrip | kLen, .step = K(512), .speed = K(-70)},
    .lo = K(12)}};
const Preset kDayNight PROGMEM = {.layers = kDayNightL, .ixMask = M(pLo), .ixFlags = ixRev};

// ---- patterns

// Tartan: blocks of the palette's clean colours (8 LEDs) crossed by darker stripes every 7 LEDs; both
// creep in opposite directions, so the check slowly shifts. Effect: stripe darkness.
const Layer kTartanL[] PROGMEM = {{.mode = kBands,
    .c = {Wave{.shape = kSaw, .flags = kWhole, .step = K(2730), .speed = K(150)}},
    .b = {.shape = kSquare, .step = K(9362), .speed = K(-250)},
    .arg = K(26214), .lo = K(255), .hi = K(80), .edge = K(40)}};   // the square's lit 40 % is the dark stripe
const Preset kTartan PROGMEM = {.layers = kTartanL, .ixMask = M(pHi), .ixFlags = ixRev};

// Melt: clean colour blocks drifting slowly; their edges soften until the blocks melt into a smooth
// gradient, then sharpen again (81 s). Effect: blocks per strip.
const Layer kMeltL[] PROGMEM = {{.mode = kBands,
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(512), .speed = K(150)}},
    .edge = S(0, 255, 380)}};
const Preset kMelt PROGMEM = {.layers = kMeltL, .ixMask = M(pC0Step), .ixA = 32};

// Stained Glass: hard-edged colour panes of uneven width (two slow waves summed) that drift, split and merge.
// Effect: pane size.
const Layer kStainedL[] PROGMEM = {{.mode = kBands,
    .c = {Wave{.shape = kSine, .step = K(1092), .speed = K(130)}, Wave{.shape = kTri, .step = K(1771), .speed = K(-180)}},
    .edge = K(24)}};
const Preset kStained PROGMEM = {.layers = kStainedL, .ixMask = M(pC0Step) | M(pC1Step), .ixA = 32, .ixFlags = ixInv};

// Kaleidoscope: two waves through the palette, brightness following the colour, mirrored around the centre:
// symmetric blobs open and close. Effect: blob size.
const Layer kKaleidoL[] PROGMEM = {{.flags = lCoupled | lStretch,
    .c = {Wave{.shape = kSine, .step = K(1638), .speed = K(160)}, Wave{.shape = kTri, .step = K(2427), .speed = K(-250)}},
    .thr = K(40)}};
const Preset kKaleido PROGMEM = {.layers = kKaleidoL, .flags = fMirror,
    .ixMask = M(pC0Step) | M(pC1Step), .ixA = 32, .ixFlags = ixInv};

// Silk: alternate LEDs glow out of step by just over half a cycle, so a slow sheen travels along the strip
// as odd and even LEDs trade places. Effect: sheen depth.
const Layer kSilkL[] PROGMEM = {{
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .speed = K(100)}},
    .b = {.shape = kSine, .step = K(-32168), .speed = K(250)},
    .lo = K(60)}};
const Preset kSilk PROGMEM = {.layers = kSilkL, .ixMask = M(pLo), .ixFlags = ixRev};

// Spectrum Zoom: the hue wheel, mirrored; the number of rainbows breathes from one colour to many and on
// through a reversed twist (60 s). Effect: how far it zooms.
const Layer kZoomL[] PROGMEM = {{.mode = kHue,
    .c = {Wave{.shape = kSaw, .step = S(-2400, 2400, 512), .speed = K(60)}},
    .sat = K(240)}};
const Preset kZoom PROGMEM = {.layers = kZoomL, .flags = fMirror, .ixMask = M(pC0Step), .ixA = 32};

// ---- light that moves

// Pendulum Wave: eight dots swinging like pendulums of slightly different length; they fan out into
// snakes and waves and line up again every 64 s. Effect: trail.
const Layer kPendulumL[] PROGMEM = {{.flags = lSpot, .spots = 8, .spotDiv = 16, .spotHue = 8192,
    .c = {Wave{.shape = kSaw}},
    .b = {.shape = kSine, .speed = K(262), .offset = K(-16384)},
    .arg = K(256)}};
const Preset kPendulum PROGMEM = {.layers = kPendulumL, .temporal = kTrail, .tval = K(90),
    .ixMask = M(pTVal), .ixA = 5, .ixFlags = ixRev | ixInv};

// Harp String: two equal waves running opposite ways make a standing wave: still nodes, bright bellies
// that flip from side to side; the string slowly changes how many bellies it has (6 min). Effect: length.
const Layer kHarpL[] PROGMEM = {{.flags = lCoupled | lStretch,
    .c = {Wave{.shape = kSine, .step = S(1456, 3641, 41), .speed = K(400)}, Wave{.shape = kSine, .step = S(1456, 3641, 41), .speed = K(-400)}},
    .thr = K(64)}};
const Preset kHarp PROGMEM = {.layers = kHarpL, .ixMask = M(pC0Step) | M(pC1Step), .ixA = 32, .ixFlags = ixInv};

// Moire: two fine ripples (9 and 10 LEDs) beat against each other; a broad swell 90 LEDs long rolls
// through the fine pattern. Effect: ripple size.
const Layer kMoireL[] PROGMEM = {{.flags = lCoupled | lStretch,
    .c = {Wave{.shape = kSine, .step = K(7282), .speed = K(150)}, Wave{.shape = kSine, .step = K(6554), .speed = K(60)}},
    .thr = K(40)}};
const Preset kMoire PROGMEM = {.layers = kMoireL, .ixMask = M(pC0Step) | M(pC1Step), .ixA = 64, .ixFlags = ixInv};

// Heartline: double heartbeats travelling along the strip like a cardiogram, each with a fading tail.
// Effect: tail length.
const Layer kHeartlineL[] PROGMEM = {{
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .speed = K(30)}},
    .b = {.shape = kHeart, .step = K(-683), .speed = K(700)},
    .arg = K(4000)}};
const Preset kHeartline PROGMEM = {.layers = kHeartlineL, .ixMask = M(pArg), .ixA = 16};

// Searchlights: two soft beams swinging across the strip at unrelated rates (22 s and 29 s), crossing and
// parting. Effect: beam width.
const Layer kSearchL[] PROGMEM = {
    {.flags = lStretch,
     .c = {Wave{.shape = kSaw, .speed = K(12)}},
     .b = {.shape = kCubic, .flags = kStrip, .step = K(256), .offset = S(-24000, 24000, 1100)},
     .thr = K(150)},
    {.flags = lStretch,
     .c = {Wave{.shape = kSaw, .speed = K(12), .offset = K(-32768)}},
     .b = {.shape = kCubic, .flags = kStrip, .step = K(256), .offset = S(-24000, 24000, 830)},
     .thr = K(150)},
};
const Preset kSearch PROGMEM = {.layers = kSearchL, .count = 2, .blend = kMax, .ixMask = M(pThr), .ixFlags = ixRev};

// Lighthouse: a dim glow with one bright beam sweeping round and round, a white core at its crest.
// Effect: beam width.
const Layer kLighthouseL[] PROGMEM = {{.flags = lStretch,
    .c = {Wave{.shape = kSaw, .speed = K(10)}},
    .b = {.shape = kSin2, .flags = kStrip, .step = K(256), .speed = K(250)},
    .lo = K(18), .thr = K(150)}};
const Preset kLighthouse PROGMEM = {.layers = kLighthouseL, .ixMask = M(pThr), .ixFlags = ixRev,
    .hiTint = Rgb(2, 2, 2), .hiThr = K(100)};

// Helix: two strands of short glows running opposite ways in complementary colours, braiding where they
// cross. Effect: strand spacing.
const Layer kHelixL[] PROGMEM = {
    {.flags = lStretch,
     .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .speed = K(30)}},
     .b = {.shape = kSin2, .step = K(2730), .speed = K(500)},
     .thr = K(110)},
    {.flags = lStretch,
     .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .speed = K(30), .offset = K(-32768)}},
     .b = {.shape = kSin2, .step = K(2730), .speed = K(-500)},
     .thr = K(110)},
};
const Preset kHelix PROGMEM = {.layers = kHelixL, .count = 2, .blend = kMax, .ixMask = M(pBStep), .ixA = 32, .ixFlags = ixInv};

// Passing Trains: two trains of coloured cars pass each other; where cars overlap their colours add.
// Effect: car length.
const Layer kTrainsL[] PROGMEM = {
    {.flags = lBandsB, .mode = kBands,
     .c = {Wave{.shape = kSaw}},
     .b = {.shape = kSquare, .step = K(3277), .speed = K(420)},
     .arg = K(26000), .hi = K(200)},
    {.flags = lBandsB, .mode = kBands,
     .c = {Wave{.shape = kSaw}},
     .b = {.shape = kSquare, .step = K(2621), .speed = K(-330)},
     .arg = K(26000), .hi = K(200)},
};
const Preset kTrains PROGMEM = {.layers = kTrainsL, .count = 2, .blend = kAdd, .ixMask = M(pArg), .ixA = 32};

// Marquee: theatre lights, every third bulb lit and stepping along; each lit group its own clean colour.
// Effect: how bright the unlit bulbs stay.
const Layer kMarqueeL[] PROGMEM = {{.flags = lBandsB, .mode = kBands,
    .c = {Wave{.shape = kSaw}},
    .b = {.shape = kSquare, .step = K(-21845), .speed = K(1748)},
    .arg = K(21845), .lo = K(25)}};
const Preset kMarquee PROGMEM = {.layers = kMarqueeL, .ixMask = M(pLo), .ixA = 16};

// Prism: a red, a green and a blue light wave of different lengths, running different ways and slowly
// changing length (8..11 min); where they overlap they mix into yellow, cyan, magenta and white.
// Effect: wave length.
const Layer kPrismL[] PROGMEM = {
    {.mode = kHue, .c = {Wave{.shape = kSaw}}, .b = {.shape = kSine, .step = S(1200, 1600, 23), .speed = K(300)}},
    {.mode = kHue, .c = {Wave{.shape = kSaw, .offset = K(21845)}}, .b = {.shape = kSine, .step = S(1600, 2000, 29), .speed = K(-220)}},
    {.mode = kHue, .c = {Wave{.shape = kSaw, .offset = K(-21846)}}, .b = {.shape = kSine, .step = S(2100, 2500, 31), .speed = K(170)}},
};
const Preset kPrism PROGMEM = {.layers = kPrismL, .count = 3, .blend = kAdd, .ixMask = M(pBStep), .ixA = 64, .ixFlags = ixInv};

// ---- textures

// Lava Lamp: heat-coloured blobs rising and sinking; the shapes bulge and pinch as a slow warp drifts
// through them, and only the hot cores glow. Effect: how much glows.
const Layer kLavaL[] PROGMEM = {{.flags = lCoupled | lStretch,
    .c = {Wave{.shape = kCubic, .step = K(1100), .offset = S(-16384, 16384, 1500), .warpAmp = 500, .warpStep = 300, .warpSpeed = 25},
          Wave{.shape = kSine, .step = K(1700), .offset = S(0, 32767, 1200)}},
    .thr = S(70, 120, 500)}};
const Preset kLava PROGMEM = {.layers = kLavaL, .temporal = kSmooth, .tval = K(64), .ixMask = M(pThr), .ixFlags = ixRev};

// Aurora Curtain: green-violet folds that ripple sideways (a drifting warp) under two slow light swells.
// Effect: fold size.
const Layer kCurtainL[] PROGMEM = {{
    .c = {Wave{.shape = kSine, .step = K(1400), .speed = K(90), .warpAmp = 900, .warpStep = 180, .warpSpeed = 25}},
    .b = {.shape = kSin2, .flags = kStrip, .step = K(512), .speed = K(-200)},
    .lo = K(30)}};
const Preset kCurtain PROGMEM = {.layers = kCurtainL, .temporal = kSmooth, .tval = K(96), .ixMask = M(pC0Step), .ixA = 32, .ixFlags = ixInv};

// Glimmer: a calm drifting palette with white glints running over its brighter parts.
// Effect: how many glints.
const Layer kGlimmerL[] PROGMEM = {{
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(384), .speed = K(200)}}}};
const Preset kGlimmer PROGMEM = {.layers = kGlimmerL, .ixMask = M(pHiThr), .ixFlags = ixRev,
    .hiTint = Rgb(1, 1, 1), .hiThr = K(100), .hiAmp = 60, .hiStep = 2600, .hiSpeed = 450};

// ---- long stories

// Daydream: every number drifts on its own slow sine (6..11 min periods): wave sizes, light depth, even
// the direction. The combined picture practically never repeats.
const Layer kDaydreamL[] PROGMEM = {{
    .c = {Wave{.shape = kTri, .step = S(600, 2600, 74), .speed = S(-600, 600, 46)},
          Wave{.shape = kSine, .step = S(900, 1900, 106), .speed = K(150)}},
    .b = {.shape = kSin2, .step = S(1500, 6000, 94), .speed = S(-900, 900, 58)},
    .lo = S(0, 200, 61)}};
const Preset kDaydream PROGMEM = {.layers = kDaydreamL, .temporal = kSmooth, .tval = K(128), .ixMask = M(pC0Step) | M(pC1Step), .ixA = 32, .ixFlags = ixInv};

// Surprise: a new look on every start: wave length, speeds, direction, light depth and, 1 start in 3,
// clean bands, all drawn at random.
const Layer kSurpriseL[] PROGMEM = {{.flags = lRandDir | lBandsB, .bandsChance = 85,
    .c = {Wave{.shape = kTri, .flags = kStrip | kLen, .step = R(64, 1024, 1), .speed = R(-400, 400, 2)}},
    .b = {.shape = kSin2, .step = R(1000, 8000, 3), .speed = R(-900, 900, 4)},
    .lo = R(0, 180, 5)}};
const Preset kSurprise PROGMEM = {.layers = kSurpriseL, .temporal = kSmooth, .tval = K(160)};

}  // namespace

void fxNStillGrad(Fx& fx) { run(fx, &kStillGrad); }
void fxNBulbs(Fx& fx) { run(fx, &kBulbs); }
void fxNEmber(Fx& fx) { run(fx, &kEmber); }
void fxNTide(Fx& fx) { run(fx, &kTide); }
void fxNSwell(Fx& fx) { run(fx, &kSwell); }
void fxNSway(Fx& fx) { run(fx, &kSway); }
void fxNDayNight(Fx& fx) { run(fx, &kDayNight); }
void fxNTartan(Fx& fx) { run(fx, &kTartan); }
void fxNMelt(Fx& fx) { run(fx, &kMelt); }
void fxNStained(Fx& fx) { run(fx, &kStained); }
void fxNKaleido(Fx& fx) { run(fx, &kKaleido); }
void fxNSilk(Fx& fx) { run(fx, &kSilk); }
void fxNZoom(Fx& fx) { run(fx, &kZoom); }
void fxNPendulum(Fx& fx) { run(fx, &kPendulum); }
void fxNHarp(Fx& fx) { run(fx, &kHarp); }
void fxNMoire(Fx& fx) { run(fx, &kMoire); }
void fxNHeartline(Fx& fx) { run(fx, &kHeartline); }
void fxNSearch(Fx& fx) { run(fx, &kSearch); }
void fxNLighthouse(Fx& fx) { run(fx, &kLighthouse); }
void fxNHelix(Fx& fx) { run(fx, &kHelix); }
void fxNTrains(Fx& fx) { run(fx, &kTrains); }
void fxNMarquee(Fx& fx) { run(fx, &kMarquee); }
void fxNPrism(Fx& fx) { run(fx, &kPrism); }
void fxNLava(Fx& fx) { run(fx, &kLava); }
void fxNCurtain(Fx& fx) { run(fx, &kCurtain); }
void fxNGlimmer(Fx& fx) { run(fx, &kGlimmer); }
void fxNDaydream(Fx& fx) { run(fx, &kDaydream); }
void fxNSurprise(Fx& fx) { run(fx, &kSurprise); }
