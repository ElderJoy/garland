// Pacifica — Mark Kriegsman & Mary Corey March (MIT, FastLED examples/Pacifica), WLED v0.14.4 angle slider.
#include "fx/fx.h"
#include "pal/gamma.h"

using namespace m8;

static const uint32_t kPal1[16] PROGMEM = {0x000507, 0x000409, 0x00030B, 0x00030D, 0x000210, 0x000212, 0x000114, 0x000117,
                                           0x000019, 0x00001C, 0x000026, 0x000031, 0x00003B, 0x000046, 0x14554B, 0x28AA50};
static const uint32_t kPal2[16] PROGMEM = {0x000507, 0x000409, 0x00030B, 0x00030D, 0x000210, 0x000212, 0x000114, 0x000117,
                                           0x000019, 0x00001C, 0x000026, 0x000031, 0x00003B, 0x000046, 0x0C5F52, 0x19BE5F};
static const uint32_t kPal3[16] PROGMEM = {0x000208, 0x00030E, 0x000514, 0x00061A, 0x000820, 0x000927, 0x000B2D, 0x000C33,
                                           0x000E39, 0x001040, 0x001450, 0x001860, 0x001C70, 0x002080, 0x1040BF, 0x2060FF};

// FastLED ColorFromPalette(CRGBPalette16, index, bri, LINEARBLEND)
static Rgb pal16(const uint32_t* p, uint8_t index, uint8_t bri) {
    const uint8_t hi4 = index >> 4, lo4 = index & 0x0F;
    Rgb c(uint32_t(pgm_read_dword(p + hi4)));
    if (lo4) {
        const Rgb d(uint32_t(pgm_read_dword(p + ((hi4 + 1) & 0x0F))));
        const uint8_t f2 = uint8_t(lo4 << 4), f1 = uint8_t(255 - f2);
        c = Rgb(uint8_t(scale8(c.r, f1) + scale8(d.r, f2)), uint8_t(scale8(c.g, f1) + scale8(d.g, f2)),
                uint8_t(scale8(c.b, f1) + scale8(d.b, f2)));
    }
    return c.scaled(bri);
}

namespace {
struct Layer {
    const uint32_t* pal;
    uint16_t ci, angle, scaleHalf;
    uint8_t bri;
};
}  // namespace

static void buildUngamma(uint8_t* lut) {        // FastLED originals are authored for raw output
    for (uint16_t v = 0; v < 256; ++v) {
        uint8_t lo = 0, hi = 255;
        while (lo < hi) {
            const uint8_t mid = uint8_t((lo + hi) >> 1);
            if (pgm_read_byte(&kBriCurve[mid]) >= v) hi = mid; else lo = uint8_t(mid + 1);
        }
        lut[v] = v ? lo : 0;
    }
}

static uint8_t avgLight(const Rgb& c) { return uint8_t(scale8(c.r, 85) + scale8(c.g, 85) + scale8(c.b, 85)); }

// Own colours (ocean palettes); intensity = wave size: scales every layer's spatial frequency
// 3x (0, short choppy waves) .. 0.6x (255, long swells); 128 = the original.
void fxPacifica(Fx& fx) {
    uint8_t* ug = fx.alloc<uint8_t>(256);
    if (!ug) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    if (ug[255] == 0) buildUngamma(ug);

    const uint32_t t = fx.now, dms = fx.dt;
    uint16_t s1 = fx.aux0, s2 = fx.aux1, s3 = uint16_t(fx.step), s4 = uint16_t(fx.step >> 16);
    const uint32_t d1 = (dms * beatsin16(3, 179, 269, t)) / 256;
    const uint32_t d2 = (dms * beatsin16(4, 179, 269, t)) / 256;
    const uint32_t d21 = (d1 + d2) / 2;
    s1 = uint16_t(s1 + d1 * beatsin88(1011, 10, 13, t));
    s2 = uint16_t(s2 - d21 * beatsin88(777, 8, 11, t));
    s3 = uint16_t(s3 - d1 * beatsin88(501, 5, 7, t));
    s4 = uint16_t(s4 - d2 * beatsin88(257, 4, 6, t));
    fx.aux0 = s1; fx.aux1 = s2; fx.step = (uint32_t(s4) << 16) | s3;

    Layer L[4] = {
        {kPal1, s1, uint16_t(0 - beat16(301, t)), uint16_t((beatsin16(3, 11 * 256, 14 * 256, t) >> 1) + 20), beatsin8(10, 70, 130, t)},
        {kPal2, s2, beat16(401, t),               uint16_t((beatsin16(4, 6 * 256, 9 * 256, t) >> 1) + 20),   beatsin8(17, 40, 80, t)},
        {kPal3, s3, uint16_t(0 - beat16(503, t)), uint16_t((6 * 256 >> 1) + 20),                             beatsin8(9, 10, 38, t)},
        {kPal3, s4, beat16(601, t),               uint16_t((5 * 256 >> 1) + 20),                             beatsin8(8, 10, 28, t)},
    };
    const uint16_t angleStep = 250;
    const uint32_t sizeQ8 = 192u * 256u / (64u + fx.intensity);   // 128 → 256 = 1x
    for (Layer& l : L) l.scaleHalf = uint16_t(l.scaleHalf * sizeQ8 >> 8);
    const uint8_t baseThreshold = beatsin8(9, 55, 65, t);
    uint8_t wave = beat8(7, t);

    for (uint16_t i = 0; i < fx.n; ++i) {
        Rgb c(2, 6, 10);
        for (Layer& l : L) {                             // FastLED pacifica_one_layer, incremental per LED
            l.angle = uint16_t(l.angle + angleStep);
            const uint16_t s16 = uint16_t(sin16(l.angle) + 32768);
            l.ci = uint16_t(l.ci + scale16(s16, l.scaleHalf) + l.scaleHalf);
            const uint16_t si16 = uint16_t(sin16(l.ci) + 32768);
            c.add(pal16(l.pal, uint8_t(scale16(si16, 240)), l.bri));
        }
        const uint8_t threshold = uint8_t(scale8(sin8(wave), 20) + baseThreshold);   // whitecaps
        wave = uint8_t(wave + 7);
        const uint8_t light = avgLight(c);
        if (light > threshold) {
            const uint8_t o = uint8_t(light - threshold), o2 = qadd8(o, o);
            c.add(Rgb(o, o2, qadd8(o2, o2)));
        }
        c.b = scale8(c.b, 145);                          // deepen the blues and greens
        c.g = scale8(c.g, 200);
        if (c.r < 2) c.r = 2;
        if (c.g < 5) c.g = 5;
        if (c.b < 7) c.b = 7;
        fx.px[i] = Rgb(ug[c.r], ug[c.g], ug[c.b]);
    }
}
