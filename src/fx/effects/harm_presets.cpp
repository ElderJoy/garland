// The 16 wave effects rebuilt on the harmonic engine (fx/harmonic.h). Each preset copies the numbers of
// its original (named on its line), converted to engine units:
//   step  = phase per LED (65536 = one cycle), or kStrip: repeats per strip x 256
//   speed = phase per ms x 16, or kLedSpeed: LEDs per 100 s
//   sine bpm = FastLED beatsin88 units (beatsin8/16 with bpm < 256 → bpm x 256)
#include "fx/harmonic.h"

using namespace harm;

namespace {

// Pacifica's ocean tables (FastLED examples/Pacifica, MIT)
const uint32_t kPac1[16] PROGMEM = {0x000507, 0x000409, 0x00030B, 0x00030D, 0x000210, 0x000212, 0x000114, 0x000117,
                                    0x000019, 0x00001C, 0x000026, 0x000031, 0x00003B, 0x000046, 0x14554B, 0x28AA50};
const uint32_t kPac2[16] PROGMEM = {0x000507, 0x000409, 0x00030B, 0x00030D, 0x000210, 0x000212, 0x000114, 0x000117,
                                    0x000019, 0x00001C, 0x000026, 0x000031, 0x00003B, 0x000046, 0x0C5F52, 0x19BE5F};
const uint32_t kPac3[16] PROGMEM = {0x000208, 0x00030E, 0x000514, 0x00061A, 0x000820, 0x000927, 0x000B2D, 0x000C33,
                                    0x000E39, 0x001040, 0x001450, 0x001860, 0x001C70, 0x002080, 0x1040BF, 0x2060FF};

// Solid (fx_basic.cpp): the whole strip one colour, walking the palette one index per 256 ms.
const Layer kSolidL[] PROGMEM = {{.c = {Wave{.shape = kSaw, .speed = K(16)}}}};
const Preset kSolid PROGMEM = {.layers = kSolidL};

// Gradient (fx_basic.cpp): the palette 5 times along the strip (Effect: 1..9), scrolling.
const Layer kGradientL[] PROGMEM = {{.c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(1280), .speed = K(256)}}}};
const Preset kGradient PROGMEM = {.layers = kGradientL, .ixMask = M(pC0Step), .ixA = 32};

// Long Waves (legacy_waves.cpp): palette spread 360..720 LEDs, 1 start in 5 as solid bands, random direction
// and speed, a glow ripple 50..75 % brightness, 4..13 LEDs long, drifting either way. Effect: wave length.
const Layer kLongL[] PROGMEM = {{.flags = lRandDir, .bandsChance = 51,
    .c = {Wave{.shape = kSaw, .flags = kStrip | kLedSpeed | kLen, .step = R(640, 1280, 1), .speed = R(2174, 6087, 2)}},
    .b = {.shape = kTri, .flags = kRandSign, .step = R(5120, 15360, 3), .speed = R(712, 1425, 4)},
    .lo = K(127), .hi = K(191)}};
const Preset kLong PROGMEM = {.layers = kLongL, .ixMask = M(pC0Step)};

// Short Waves (legacy_waves.cpp): waves 10..30 LEDs, each fading toward its edges on bright palettes.
const Layer kShortL[] PROGMEM = {{.flags = lRandDir | lBandsB | lBrightOnly, .bandsChance = 51,
    .c = {Wave{.shape = kSaw, .flags = kStrip | kLedSpeed | kLen, .step = R(128, 384, 1), .speed = R(2174, 6087, 2)}},
    .b = {.shape = kTri, .flags = kLock | kLen, .step = R(10, 30, 1)},
    .lo = R(35, 75, 3)}};
const Preset kShort PROGMEM = {.layers = kShortL, .ixMask = M(pC0Step) | M(pBStep)};

// Wave Comets (legacy_waves.cpp): comet trains 10..40 LEDs, tail fading to black behind each head.
const Layer kCometsL[] PROGMEM = {{.flags = lRandDir | lBandsB, .bandsChance = 102,
    .c = {Wave{.shape = kSaw, .flags = kStrip | kLedSpeed | kLen, .step = R(128, 512, 1), .speed = R(2174, 6087, 2)}},
    .b = {.shape = kSawDn, .flags = kLock | kLen, .step = R(10, 40, 1)},
    .lo = K(20)}};   // the original's integer fade step never quite reaches black
const Preset kComets PROGMEM = {.layers = kCometsL, .ixMask = M(pC0Step) | M(pBStep)};

// Colorwaves (b1_colorwaves.cpp): the palette's first half there and back, breathing bright bands; six sines.
const Layer kColorwavesL[] PROGMEM = {{.imax = 120,
    .c = {Wave{.shape = kTri, .step = S(301, 1506, 113), .speed = S(80, 144, 400)}},
    .b = {.shape = kSin2, .step = S(6400, 10240, 203), .speed = S(368, 960, 147)},
    .lo = S(159, 31, 341)}};
const Preset kColorwaves PROGMEM = {.layers = kColorwavesL, .temporal = kSmooth, .tval = K(128), .ixMask = M(pC0Step)};

// Pride (b1_pride.cpp): Colorwaves on the hue wheel, wider colour swings, breathing saturation.
const Layer kPrideL[] PROGMEM = {{.mode = kHue,
    .c = {Wave{.shape = kSaw, .step = S(1, 3000, 113), .speed = S(80, 144, 400)}},
    .b = {.shape = kSin2, .step = S(6400, 10240, 203), .speed = S(368, 960, 147)},
    .lo = S(159, 31, 341), .sat = S(220, 250, 87)}};
const Preset kPride PROGMEM = {.layers = kPrideL, .temporal = kSmooth, .flags = fUngamma, .tval = K(64)};

// Plasma (b2_waves.cpp): two swinging waves summed; brightness follows the colour, a dark band breathes.
const Layer kPlasmaL[] PROGMEM = {{.flags = lCoupled,
    .c = {Wave{.shape = kCubic, .step = K(3584), .offset = S(-16384, 16384, 1536)},
          Wave{.shape = kSine, .step = K(2304), .offset = S(0, 32767, 1792)}},
    .thr = S(0, 64, 1792)}};
const Preset kPlasma PROGMEM = {.layers = kPlasmaL, .ixMask = M(pThr), .ixFlags = ixRev};

// Lake (b2_waves.cpp): two calm swinging waves, dark troughs cut by a breathing threshold.
const Layer kLakeL[] PROGMEM = {{.flags = lCoupled,
    .c = {Wave{.shape = kSine, .step = K(3840), .offset = S(0, 32767, 3584)},
          Wave{.shape = kCubic, .step = K(5888), .offset = S(-16384, 16384, 3328)}},
    .thr = S(0, 80, 3584)}};
const Preset kLake PROGMEM = {.layers = kLakeL, .ixMask = M(pThr)};

// Pacifica (b1_pacifica.cpp): four ocean layers with bunching waves, added, whitecaps on the crests.
const Layer kPacificaL[] PROGMEM = {
    {.mode = kP16, .imax = 240, .p16 = kPac1,
     .c = {Wave{.shape = kSine, .step = S(2142, 2718, 768), .speed = S(112, 219, 1011), .warpAmp = 800, .warpStep = 250, .warpSpeed = -21}},
     .hi = S(70, 130, 2560)},
    {.mode = kP16, .imax = 240, .p16 = kPac2,
     .c = {Wave{.shape = kSine, .step = S(1182, 1758, 1024), .speed = S(-90, -184, 777), .warpAmp = 490, .warpStep = 250, .warpSpeed = 27}},
     .hi = S(40, 80, 4352)},
    {.mode = kP16, .imax = 240, .p16 = kPac3,
     .c = {Wave{.shape = kSine, .step = K(1182), .speed = S(-56, -118, 501), .warpAmp = 394, .warpStep = 250, .warpSpeed = -34}},
     .hi = S(10, 38, 2304)},
    {.mode = kP16, .imax = 240, .p16 = kPac3,
     .c = {Wave{.shape = kSine, .step = K(990), .speed = S(-45, -101, 257), .warpAmp = 330, .warpStep = 250, .warpSpeed = 41}},
     .hi = S(10, 28, 2048)},
};
const Preset kPacifica PROGMEM = {.layers = kPacificaL, .count = 4, .blend = kAdd, .flags = fUngamma,
    .ixMask = M(pC0Step), .ixA = 64, .ixFlags = ixInv,
    .back = Rgb(2, 6, 10), .tint = Rgb(255, 200, 145), .floor = Rgb(2, 5, 7), .hiTint = Rgb(1, 2, 4),
    .hiThr = S(55, 65, 2304), .hiAmp = 20, .hiStep = 1792, .hiSpeed = 122};

// Heartbeat (b2_misc.cpp): the palette once along the strip, a double beat at 56 bpm, each decaying.
const Layer kHeartbeatL[] PROGMEM = {{
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256)}},
    .b = {.shape = kHeart, .speed = K(979)},
    .arg = K(16014)}};
const Preset kHeartbeat PROGMEM = {.layers = kHeartbeatL, .ixMask = M(pArg), .ixA = 6, .ixFlags = ixInv};

// Tri-colour Chase (b1_chase.cpp): blocks of the first three clean colours, one LED step per 304 ms.
const Layer kTriColorL[] PROGMEM = {{.mode = kBands, .cap = 3,
    .c = {Wave{.shape = kSaw, .flags = kLedSpeed | kWhole, .step = K(2427), .speed = K(-329)}}}};
const Preset kTriColor PROGMEM = {.layers = kTriColorL, .ixMask = M(pC0Step), .ixA = 16, .ixFlags = ixInv};

// Railway (b1_railway.cpp): neighbours swap two colours every 5.1 s; Effect = how long the cross-fade takes.
const Layer kRailL[] PROGMEM = {{.mode = kBands, .cap = 2,
    .c = {Wave{.shape = kSaw, .step = K(-32768), .speed = K(102)}},
    .edge = K(128)}};
const Preset kRail PROGMEM = {.layers = kRailL, .ixMask = M(pEdge)};

// Sinelon (b1_sinelon.cpp): one dot swinging end to end every 5 s, coloured by where it is, with a trail.
const Layer kSinelonL[] PROGMEM = {{.flags = lSpot,
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256)}},
    .b = {.shape = kSine, .speed = K(210)},
    .arg = K(256)}};
const Preset kSinelon PROGMEM = {.layers = kSinelonL, .temporal = kTrail, .tval = K(141),
    .ixMask = M(pTVal), .ixA = 5, .ixFlags = ixRev | ixInv};

// Larson Scanner (b2_misc.cpp): one dot sweeping at constant speed, a long trail.
const Layer kLarsonL[] PROGMEM = {{.flags = lSpot,
    .c = {Wave{.shape = kSaw, .flags = kStrip, .step = K(256)}},
    .b = {.shape = kTri, .speed = K(320), .offset = K(-32768)},   // starts at the far end, moving down
    .arg = K(256)}};
const Preset kLarson PROGMEM = {.layers = kLarsonL, .temporal = kTrail, .tval = K(880),   // the original's truncating fade clears the faint tail sooner
    .ixMask = M(pTVal), .ixA = 1, .ixFlags = ixRev};

// Juggle (b1_juggle.cpp): eight dots at eight unrelated rates, each its own palette colour, short trails.
const Layer kJuggleL[] PROGMEM = {{.flags = lSpot, .spots = 8, .spotDiv = 7, .spotHue = 8192,
    .c = {Wave{.shape = kSaw}},
    .b = {.shape = kSine, .speed = K(69)},
    .arg = K(256)}};
const Preset kJuggle PROGMEM = {.layers = kJuggleL, .temporal = kTrail, .tval = K(35),
    .ixMask = M(pTVal), .ixFlags = ixRev | ixInv};

}  // namespace

void fxHSolid(Fx& fx) { run(fx, &kSolid); }
void fxHGradient(Fx& fx) { run(fx, &kGradient); }
void fxHLongWaves(Fx& fx) { run(fx, &kLong); }
void fxHShortWaves(Fx& fx) { run(fx, &kShort); }
void fxHWaveComets(Fx& fx) { run(fx, &kComets); }
void fxHColorwaves(Fx& fx) { run(fx, &kColorwaves); }
void fxHPride(Fx& fx) { run(fx, &kPride); }
void fxHPlasma(Fx& fx) { run(fx, &kPlasma); }
void fxHLake(Fx& fx) { run(fx, &kLake); }
void fxHPacifica(Fx& fx) { run(fx, &kPacifica); }
void fxHHeartbeat(Fx& fx) { run(fx, &kHeartbeat); }
void fxHTriColor(Fx& fx) { run(fx, &kTriColor); }
void fxHRailway(Fx& fx) { run(fx, &kRail); }
void fxHSinelon(Fx& fx) { run(fx, &kSinelon); }
void fxHLarson(Fx& fx) { run(fx, &kLarson); }
void fxHJuggle(Fx& fx) { run(fx, &kJuggle); }
