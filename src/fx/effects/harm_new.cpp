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

// ---- events: the layer shows only now and then, each time somewhere new

// lightning: a bright, slightly blue-white part of the sky that flashes and falls off at once
constexpr Layer kBolt1 = {.flags = lFlash | lStretch, .mode = kHue, .imax = 170,
    .b = {.shape = kSin2, .flags = kStrip, .step = R(100, 300, 1), .offset = R(-32768, 32767, 2)},
    .thr = R(60, 160, 3), .sat = K(30), .evGapMin = 3, .evGapMax = 11, .evLen = 450};
constexpr Layer kBolt2 = {.flags = lFlash | lStretch, .mode = kHue, .imax = 170,
    .b = {.shape = kSin2, .flags = kStrip, .step = R(150, 400, 1), .offset = R(-32768, 32767, 2)},
    .thr = R(40, 140, 3), .sat = K(60), .evGapMin = 5, .evGapMax = 17, .evLen = 800};
// a shooting star: one dot crossing the whole strip in under 2 s, either way, with a fading tail (kTrail)
constexpr Layer kMeteor1 = {.flags = lSpot, .mode = kHue, .imax = 160,
    .b = {.shape = kSaw, .flags = kRandSign, .speed = K(580)}, .arg = K(512), .sat = K(70),
    .evGapMin = 3, .evGapMax = 12, .evLen = 1500};
constexpr Layer kMeteor2 = {.flags = lSpot, .mode = kHue, .imax = 40,
    .b = {.shape = kSaw, .flags = kRandSign, .speed = K(700)}, .arg = K(384), .sat = K(110),
    .evGapMin = 6, .evGapMax = 20, .evLen = 1200};

// Thunderstorm: dark clouds drift; now and then lightning lights part of the sky for a moment, sometimes a
// second flash elsewhere. Effect: cloud size.
const Layer kStormL[] PROGMEM = {
    {.c = {Wave{.shape = kSine, .flags = kStrip, .step = K(320), .speed = K(60)}},
     .b = {.shape = kSine, .flags = kStrip, .step = K(700), .speed = K(-90)}, .hi = K(55)},
    kBolt1, kBolt2};
const Preset kStorm PROGMEM = {.layers = kStormL, .count = 3, .blend = kAdd, .ixMask = M(pC0Step), .ixA = 64, .ixFlags = ixInv};

// Shooting Stars: a faint, slowly shifting star field; every few seconds a star shoots across the whole
// strip, either way, and its tail fades. Effect: how many faint stars.
const Layer kMeteorsL[] PROGMEM = {
    {.flags = lStretch, .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .speed = K(12)}},
     .b = {.shape = kSin2, .step = K(9000), .speed = K(25)}, .hi = K(70), .thr = K(150)},
    kMeteor1, kMeteor2};
const Preset kMeteors PROGMEM = {.layers = kMeteorsL, .count = 3, .blend = kAdd, .temporal = kTrail, .tval = K(220),
    .ixMask = M(pThr), .ixFlags = ixRev};

// a firefly: a small yellow-green light that glows up somewhere and fades, drifting a little
constexpr Layer fly(uint8_t gapMin, uint8_t gapMax, uint16_t len) {
    return Layer{.flags = lSpot, .mode = kHue, .c = {Wave{.shape = kSaw, .offset = R(11000, 17000, 1)}},
        .b = {.shape = kSaw, .flags = kRandSign, .speed = R(2, 8, 2), .offset = R(-32768, 32767, 3)}, .arg = K(768),
        .evGapMin = gapMin, .evGapMax = gapMax, .evLen = len};
}

// Fireflies: a dark meadow, barely lit; small lights glow up here and there and fade. Effect: meadow light.
const Layer kFirefliesL[] PROGMEM = {
    {.c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(200), .speed = K(20)}},
     .b = {.shape = kSine, .flags = kStrip, .step = K(300), .speed = K(40)}, .hi = K(45)},
    fly(1, 5, 1800), fly(2, 7, 2400), fly(1, 6, 3000)};
const Preset kFireflies PROGMEM = {.layers = kFirefliesL, .count = 4, .blend = kAdd, .ixMask = M(pHi)};

// a gust: a bright swell that rolls across the strip in about 1.5 s, either way, twice
constexpr Layer kGust = {.flags = lStretch, .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .speed = K(60)}},
    .b = {.shape = kSin2, .flags = kStrip | kRandSign, .step = K(256), .speed = K(600), .offset = R(-32768, 32767, 1)},
    .thr = K(170), .evGapMin = 4, .evGapMax = 12, .evLen = 3000};

// Gusts: a calm palette drifting; every few seconds a gust of light rolls across it. Effect: gust length.
const Layer kGustsL[] PROGMEM = {
    {.c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .speed = K(40)}}, .hi = K(110)}, kGust};
const Preset kGusts PROGMEM = {.layers = kGustsL, .count = 2, .blend = kAdd, .ixMask = M(pBStep), .ixA = 64, .ixFlags = ixInv};

// Sunbreak: a grey-blue overcast sky; now and then a warm beam of sun breaks through somewhere, slowly widens
// and fades (about 9 s). Effect: beam width.
const Layer kSunbreakL[] PROGMEM = {
    {.c = {Wave{.shape = kSine, .flags = kStrip, .step = K(200), .speed = K(30)}},
     .b = {.shape = kSine, .flags = kStrip, .step = K(500), .speed = K(-50)}, .lo = K(40), .hi = K(120)},
    {.flags = lStretch, .mode = kHue, .c = {Wave{.shape = kSaw, .offset = K(7000)}},
     .b = {.shape = kSin2, .flags = kStrip, .step = R(180, 320, 1), .speed = K(8), .offset = R(-32768, 32767, 2)},
     .thr = K(120), .sat = K(180), .evGapMin = 6, .evGapMax = 20, .evLen = 9000}};
const Preset kSunbreak PROGMEM = {.layers = kSunbreakL, .count = 2, .blend = kAdd, .ixMask = M(pThr), .ixFlags = ixRev};

// a drop: a palette colour that splashes at a random place and spreads out as it fades
constexpr Layer drop(uint8_t gapMax, uint16_t len, const uint32_t* p16 = nullptr) {
    return Layer{.flags = lGrow | lFlash | lStretch, .mode = uint8_t(p16 ? kP16 : kPal), .p16 = p16,
        .c = {Wave{.shape = kSaw, .offset = R(-32768, 32767, 1)}},
        .b = {.shape = kSin2, .flags = kStrip, .step = R(256, 900, 2), .offset = R(-32768, 32767, 3)},
        .thr = K(150), .evGapMin = 0, .evGapMax = gapMax, .evLen = len};
}

// Raindrops: a dim wet glow; drops splash here and there, each a ring of colour that spreads and fades.
// Effect: splash size.
const Layer kRaindropsL[] PROGMEM = {
    {.c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .speed = K(25)}}, .hi = K(60)},
    drop(3, 1400), drop(2, 1100), drop(4, 1700)};
const Preset kRaindrops PROGMEM = {.layers = kRaindropsL, .count = 4, .blend = kAdd, .ixMask = M(pThr), .ixFlags = ixRev};

// a blossom: a palette colour that opens slowly from a point, glows and closes again (5..7 s)
constexpr Layer bloom(uint8_t gapMax, uint16_t len) {
    return Layer{.flags = lGrow | lStretch, .c = {Wave{.shape = kSaw, .offset = R(-32768, 32767, 1)}},
        .b = {.shape = kSin2, .flags = kStrip, .step = R(200, 600, 2), .offset = R(-32768, 32767, 3)},
        .thr = K(110), .evGapMin = 0, .evGapMax = gapMax, .evLen = len};
}

// Blossom: on a dark strip, flowers of palette colours open one after another, each in its own place, glow
// and close. Effect: flower size.
const Layer kBlossomL[] PROGMEM = {bloom(3, 5000), bloom(4, 6000), bloom(5, 7000), bloom(6, 5500)};
const Preset kBlossom PROGMEM = {.layers = kBlossomL, .count = 4, .blend = kMax, .ixMask = M(pThr), .ixFlags = ixRev};

// ---- suites: several looks in turn, cross-fading (harm::suite)

const uint32_t kSunsetP[16] PROGMEM = {0x5a0010, 0x8a0a08, 0xb01a00, 0xd03800, 0xe85a00, 0xf07a08, 0xf89a20, 0xffb840,
    0xffc860, 0xf0a050, 0xd87060, 0xb04870, 0x802860, 0x581848, 0x401040, 0x4a0820};
const uint32_t kDuskP[16] PROGMEM = {0x100830, 0x180c48, 0x201060, 0x301478, 0x40188a, 0x502090, 0x602890, 0x4a2a8a,
    0x30287a, 0x20206a, 0x18205a, 0x10184a, 0x0c1440, 0x081038, 0x0a0c34, 0x0c0a30};
const uint32_t kNightP[16] PROGMEM = {0x000418, 0x00061e, 0x020826, 0x040a2e, 0x060c36, 0x080e3c, 0x0a1044, 0x0c124a,
    0x0a1044, 0x080e3c, 0x060c36, 0x040a2e, 0x020826, 0x00061e, 0x000418, 0x000214};
const uint32_t kDawnP[16] PROGMEM = {0x301040, 0x582050, 0x903060, 0xc04868, 0xe06870, 0xf08870, 0xf8a070, 0xffb878,
    0xffcc88, 0xffdca0, 0xffc890, 0xf8a880, 0xe88070, 0xc05868, 0x803858, 0x501848};
const uint32_t kSkyP[16] PROGMEM = {0x1040a0, 0x1850b8, 0x2060c8, 0x3070d8, 0x4888e0, 0x60a0e8, 0x80b8f0, 0xa0d0f8,
    0xc0e0ff, 0xa0d0f8, 0x80b8f0, 0x60a0e8, 0x4888e0, 0x3070d8, 0x2060c8, 0x1850b8};
const uint32_t kCloudP[16] PROGMEM = {0x101820, 0x182430, 0x203040, 0x283848, 0x304050, 0x384858, 0x303c50, 0x283448,
    0x202c40, 0x182438, 0x101c30, 0x0c1428, 0x101828, 0x182030, 0x202838, 0x182030};
const uint32_t kRainP[16] PROGMEM = {0x081830, 0x0c2040, 0x102850, 0x183060, 0x203870, 0x284080, 0x305090, 0x3860a0,
    0x3060a0, 0x285090, 0x204080, 0x183070, 0x102860, 0x0c2050, 0x081840, 0x061430};

// Evening Story: sunset glow (70 s) → violet dusk with first glints (60 s) → deep night with shooting stars
// (90 s) → pink-gold dawn (60 s), 10 s cross-fades, then again. Own colours. Effect: size of the waves.
const Layer kEvSunL[] PROGMEM = {{.mode = kP16, .p16 = kSunsetP,
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .speed = K(30)}},
    .b = {.shape = kSine, .flags = kStrip, .step = K(300), .speed = K(70)}, .lo = K(110)}};
const Preset kEvSun PROGMEM = {.layers = kEvSunL, .ixMask = M(pC0Step), .ixA = 64};
const Layer kEvDuskL[] PROGMEM = {{.mode = kP16, .p16 = kDuskP,
    .c = {Wave{.shape = kSine, .flags = kStrip, .step = K(200), .speed = K(40)}}}};
const Preset kEvDusk PROGMEM = {.layers = kEvDuskL, .ixMask = M(pC0Step), .ixA = 64,
    .hiTint = Rgb(2, 2, 3), .hiThr = K(40), .hiAmp = 80, .hiStep = 5000, .hiSpeed = 200};
const Layer kEvNightL[] PROGMEM = {{.mode = kP16, .p16 = kNightP,
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .speed = K(15)}}}, kMeteor1, kMeteor2};
const Preset kEvNight PROGMEM = {.layers = kEvNightL, .count = 3, .blend = kAdd, .temporal = kTrail, .tval = K(200),
    .ixMask = M(pC0Step), .ixA = 64};
const Layer kEvDawnL[] PROGMEM = {{.mode = kP16, .p16 = kDawnP,
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(128), .speed = K(50)}},
    .b = {.shape = kSin2, .flags = kStrip, .step = K(256), .speed = K(100)}, .lo = K(70)}};
const Preset kEvDawn PROGMEM = {.layers = kEvDawnL, .ixMask = M(pC0Step), .ixA = 64};
const Act kEvening[] PROGMEM = {{&kEvSun, 70}, {&kEvDusk, 60}, {&kEvNight, 90}, {&kEvDawn, 60}};

// Weather: clear sky (60 s) → wind with gusts (45 s) → thunderstorm (60 s) → rain (45 s) → a rainbow (40 s),
// 8 s cross-fades, then again. Own colours. Effect: size of the clouds and waves.
const Layer kWxClearL[] PROGMEM = {{.mode = kP16, .p16 = kSkyP,
    .c = {Wave{.shape = kSine, .flags = kStrip, .step = K(200), .speed = K(35)}},
    .b = {.shape = kSine, .flags = kStrip, .step = K(400), .speed = K(-60)}, .lo = K(140)}};
const Preset kWxClear PROGMEM = {.layers = kWxClearL, .ixMask = M(pC0Step), .ixA = 64, .ixFlags = ixInv};
constexpr Layer skyGust() { Layer g = kGust; g.mode = kP16; g.p16 = kSkyP; return g; }
const Layer kWxWindL[] PROGMEM = {{.mode = kP16, .p16 = kSkyP,
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .speed = K(60)}}, .hi = K(110)}, skyGust()};
const Preset kWxWind PROGMEM = {.layers = kWxWindL, .count = 2, .blend = kAdd};
const Layer kWxStormL[] PROGMEM = {{.mode = kP16, .p16 = kCloudP,
    .c = {Wave{.shape = kSine, .flags = kStrip, .step = K(320), .speed = K(70)}},
    .b = {.shape = kSine, .flags = kStrip, .step = K(700), .speed = K(-90)}, .hi = K(90)}, kBolt1, kBolt2};
const Preset kWxStorm PROGMEM = {.layers = kWxStormL, .count = 3, .blend = kAdd, .ixMask = M(pC0Step), .ixA = 64, .ixFlags = ixInv};
const Layer kWxRainL[] PROGMEM = {{.mode = kP16, .p16 = kRainP,
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .speed = K(40)}}, .hi = K(90)},
    drop(2, 1200, kRainP), drop(2, 1000, kRainP), drop(3, 1500, kRainP)};
const Preset kWxRain PROGMEM = {.layers = kWxRainL, .count = 4, .blend = kAdd};
const Layer kWxBowL[] PROGMEM = {{.mode = kHue,
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256), .speed = K(60)}},
    .b = {.shape = kSin2, .flags = kStrip, .step = K(128), .speed = K(40)}, .lo = K(40)}};
const Preset kWxBow PROGMEM = {.layers = kWxBowL, .ixMask = M(pC0Step), .ixA = 64, .ixFlags = ixInv};
const Act kWeather[] PROGMEM = {{&kWxClear, 60}, {&kWxWind, 45}, {&kWxStorm, 60}, {&kWxRain, 45}, {&kWxBow, 40}};

// Slow Medley: Slow Tide → Silk → Melt → Daydream, 2.5 min each, melting into each other over 15 s.
// Palette colours. Effect: what each part's own slider does (length, size).
const Act kMedley[] PROGMEM = {{&kTide, 150}, {&kSilk, 150}, {&kMelt, 150}, {&kDaydream, 150}};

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
void fxNStorm(Fx& fx) { run(fx, &kStorm); }
void fxNMeteors(Fx& fx) { run(fx, &kMeteors); }
void fxNFireflies(Fx& fx) { run(fx, &kFireflies); }
void fxNGusts(Fx& fx) { run(fx, &kGusts); }
void fxNSunbreak(Fx& fx) { run(fx, &kSunbreak); }
void fxNRaindrops(Fx& fx) { run(fx, &kRaindrops); }
void fxNBlossom(Fx& fx) { run(fx, &kBlossom); }
void fxNEvening(Fx& fx) { suite(fx, kEvening, 4, 10000); }
void fxNWeather(Fx& fx) { suite(fx, kWeather, 5, 8000); }
void fxNMedley(Fx& fx) { suite(fx, kMedley, 4, 15000); }
