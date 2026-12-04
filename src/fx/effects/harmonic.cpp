// Harmonic engine renderer (fx/harmonic.h). Per frame: resolve every number, advance the motion
// accumulators, then one pass over the LEDs with all wave layers, then the dots.
// speed over size for this one file (and the inline helpers it includes): it runs per LED and frame
#pragma GCC optimize("O2")

#include "fx/harmonic.h"

#include <string.h>

#include "pal/gamma.h"

namespace harm {
namespace {

using namespace m8;

struct LState {
    uint32_t seed;
    uint32_t accC[2], accW[2], accB;
    uint32_t accS[kMaxSpots];
    int32_t remS[kMaxSpots];   // what the dot's speed ratio left over, so the ratios stay exact
    uint16_t prevS[kMaxSpots];
    uint32_t evAge;    // ms into the current event
    int32_t evLeft;    // ms to the next event
    uint8_t bands, rev, evOn, fresh;   // fresh: the dots restarted, their last position is not a trail
};

struct State {
    uint32_t trailAcc, accHi;
    uint8_t init, still;
    uint8_t ugReady;
    uint8_t ug[256];
    LState L[kMaxLayers];
};

// what one layer needs per LED this frame
struct Res {
    uint16_t ph[2], step[2], wph[2], wstep[2];
    int32_t wamp[2];
    uint32_t bph;     // brightness phase with its cycle count (lBandsB)
    int32_t bstep;
    uint16_t arg;
    int16_t lo, hi;
    uint8_t thr, edge, sat, mode, cnt;
    uint16_t edgeInv;   // 65280 / edge: the band cross-fade without a divide per LED
    uint32_t bd;        // lBandsB: bstep modulo the band cycle (cnt << 16), so the per-LED band walk is an add and a compare
    bool two, bOff;
    bool off;         // an event layer between events: not drawn
    int32_t bspeed;   // spots: phase per ms x 16
};

struct Ctx {
    const Preset* p;
    uint32_t t, seed;
    uint8_t ix;
};

uint32_t mix(uint32_t h) {
    h ^= h >> 16; h *= 0x7feb352du;
    h ^= h >> 15; h *= 0x846ca68bu;
    return h ^ (h >> 16);
}

int32_t ixScale(const Ctx& c, int32_t v) {
    int32_t f = int32_t(c.p->ixFlags & ixRev ? 256 - c.ix : c.ix) + c.p->ixA;
    int32_t ref = 128 + c.p->ixA;
    if (f < 1) f = 1;
    if (ref < 1) ref = 1;
    return c.p->ixFlags & ixInv ? int32_t(int64_t(v) * ref / f) : int32_t(int64_t(v) * f / ref);
}

int32_t val(const Ctx& c, const Prm& q, uint8_t id) {
    int32_t v = q.lo;
    if (q.bpm >= 0xFF00u) {
        const uint32_t u = mix(c.seed ^ ((q.bpm & 0xFFu) * 0x9E3779B9u)) & 0xFFFFu;
        v = q.lo + int32_t((int64_t(q.hi - q.lo) * u) >> 16);
    } else if (q.bpm) {
        const uint32_t s = uint16_t(sin16(beat88(q.bpm, c.t)) + 32768);
        v = q.lo + int32_t((int64_t(q.hi - q.lo) * s) >> 16);
    }
    if (c.p->ixMask & M(id)) v = ixScale(c, v);
    return v;
}

uint8_t u8c(int32_t v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); }
uint16_t u16c(int32_t v) { return uint16_t(v < 0 ? 0 : v > 65535 ? 65535 : v); }

// 2^(-f/256) x 256 for f 0..255: 1 - 0.693 f + 0.193 f^2, exact at both ends (a straight line under-fades short steps)
uint32_t exp2frac(uint32_t f) { return 256u - ((177u * f) >> 8) + ((49u * f * f) >> 16); }

// 2^(-x/h) x 65535: the heart's decay (x and h in phase units)
uint16_t decay(uint16_t x, uint16_t h) {
    if (!h) return 0;
    const uint32_t e = (uint32_t(x) << 8) / h;   // half-lives, Q8
    if (e >= (16u << 8)) return 0;
    return uint16_t(((65535u >> (e >> 8)) * exp2frac(e & 255u)) >> 8);
}

uint16_t shape(uint8_t s, uint16_t ph, uint16_t arg) {
    switch (s) {
        case kSine: return uint16_t(sin16(ph) + 32768);
        case kSin2: { const uint32_t x = uint16_t(sin16(ph) + 32768); return uint16_t((x * x) >> 16); }
        case kTri: return ph < 32768 ? uint16_t(ph << 1) : uint16_t((65535u - ph) << 1);
        case kCubic: return uint16_t(cubicwave8(uint8_t(ph >> 8)) * 257u);
        case kSaw: return ph;
        case kSawDn: return uint16_t(65535u - ph);
        case kSquare: return ph < arg ? 65535 : 0;
        case kHeart: return decay(ph >= 21845 ? uint16_t(ph - 21845) : ph, arg);   // two beats: 0 and 1/3
        default: return 65535;
    }
}

// FastLED ColorFromPalette(CRGBPalette16, index, 255, LINEARBLEND)
Rgb pal16(const uint32_t* p, uint8_t index) {
    const uint8_t hi4 = index >> 4, lo4 = index & 0x0F;
    Rgb c(uint32_t(pgm_read_dword(p + hi4)));
    if (lo4) c = c.lerp(Rgb(uint32_t(pgm_read_dword(p + ((hi4 + 1) & 0x0F)))), uint8_t(lo4 << 4));
    return c;
}

// band colour k: the palette's clean colours, padded with black when the layer asks for more (as the originals do)
inline Rgb band(const Fx& fx, uint16_t k) { return k < fx.pal->cleanCount() ? fx.pal->clean(k) : Rgb(); }

Rgb colourAt(const Fx& fx, const Layer& L, const Res& r, uint16_t out, uint8_t& idx) {
    idx = uint8_t((uint32_t(out) * L.imax) >> 16);
    switch (r.mode) {
        case kHue: return hsv(idx, r.sat, 255);
        case kP16: return pal16(L.p16, idx);
        case kBands: {
            const uint32_t x = (L.flags & lBandsB) ? r.bph % (uint32_t(r.cnt) << 16) : uint32_t(out) * r.cnt;
            const uint16_t k = uint16_t(x >> 16);
            const uint8_t f = uint8_t(x >> 8);
            const Rgb a = band(fx, k);
            if (!r.edge || f >= r.edge) return a;
            // soft edge: the band's start fades in from the previous colour, so the boundary has no step
            return band(fx, uint16_t(k ? k - 1 : r.cnt - 1)).lerp(a, uint8_t((f * r.edgeInv) >> 8));
        }
        default: return fx.color(idx);
    }
}

Rgb maxOf(Rgb a, Rgb b) { return Rgb(a.r > b.r ? a.r : b.r, a.g > b.g ? a.g : b.g, a.b > b.b ? a.b : b.b); }

// x / 255 without a divide, exact for 0..255 * 255 (the ESP8266 has no hardware divider)
inline uint8_t div255(uint32_t x) { return uint8_t((x + 1 + (x >> 8)) >> 8); }
inline uint8_t mapBri(uint8_t v, int16_t lo, int16_t hi) {
    return hi >= lo ? uint8_t(lo + div255(uint32_t(v) * uint32_t(hi - lo))) : uint8_t(lo - div255(uint32_t(v) * uint32_t(lo - hi)));
}

constexpr uint8_t kChunk = 32;

// one wave's shape along k LEDs, the shape chosen once per chunk instead of per LED
void wavePass(uint16_t* o, uint8_t k, uint8_t shp, uint16_t& ph, uint16_t step, uint16_t arg) {
    if (!step) {   // the same value on every LED (Heartbeat's beat)
        const uint16_t v = shape(shp, ph, arg);
        for (uint8_t i = 0; i < k; ++i) o[i] = v;
        return;
    }
    switch (shp) {
        case kSaw: for (uint8_t i = 0; i < k; ++i, ph = uint16_t(ph + step)) o[i] = ph; break;
        case kSawDn: for (uint8_t i = 0; i < k; ++i, ph = uint16_t(ph + step)) o[i] = uint16_t(65535u - ph); break;
        case kSine: for (uint8_t i = 0; i < k; ++i, ph = uint16_t(ph + step)) o[i] = uint16_t(sin16(ph) + 32768); break;
        case kSin2:
            for (uint8_t i = 0; i < k; ++i, ph = uint16_t(ph + step)) {
                const uint32_t x = uint16_t(sin16(ph) + 32768);
                o[i] = uint16_t((x * x) >> 16);
            }
            break;
        case kCubic: for (uint8_t i = 0; i < k; ++i, ph = uint16_t(ph + step)) o[i] = uint16_t(cubicwave8(uint8_t(ph >> 8)) * 257u); break;
        case kTri:
            for (uint8_t i = 0; i < k; ++i, ph = uint16_t(ph + step))
                o[i] = ph < 32768 ? uint16_t(ph << 1) : uint16_t((65535u - ph) << 1);
            break;
        default: for (uint8_t i = 0; i < k; ++i, ph = uint16_t(ph + step)) o[i] = shape(shp, ph, arg); break;
    }
}

// one colour wave along k LEDs, with the spatial warp when it has one (the step then varies per LED)
void colourPass(uint16_t* o, uint8_t k, uint8_t shp, Res& r, uint8_t w) {
    if (!r.wamp[w]) { wavePass(o, k, shp, r.ph[w], r.step[w], r.arg); return; }
    for (uint8_t i = 0; i < k; ++i) {
        r.wph[w] = uint16_t(r.wph[w] + r.wstep[w]);
        const uint16_t stp = uint16_t(r.step[w] + ((int32_t(sin16(r.wph[w])) * r.wamp[w]) >> 15));
        o[i] = shp == kSine ? uint16_t(sin16(r.ph[w]) + 32768) : shape(shp, r.ph[w], r.arg);
        r.ph[w] = uint16_t(r.ph[w] + stp);
    }
}

// one wave layer's colours for the next k LEDs; tab holds its clean colours (bands) or its 16 colours (kP16)
void layerChunk(const Fx& fx, const Layer& L, Res& r, const Rgb* tab, Rgb* col, uint8_t k) {
    uint16_t o[kChunk], o2[kChunk];
    uint8_t v[kChunk];
    colourPass(o, k, L.c[0].shape, r, 0);
    if (r.two) {
        colourPass(o2, k, L.c[1].shape, r, 1);
        for (uint8_t i = 0; i < k; ++i) o[i] = uint16_t((uint32_t(o[i]) + o2[i]) >> 1);
    }
    // brightness: the colour index (coupled), full, or the brightness wave
    const uint32_t bph0 = r.bph;
    const bool byB = r.mode == kBands && (L.flags & lBandsB);   // bph is then kept below cnt << 16
    if (L.flags & lCoupled) {
        for (uint8_t i = 0; i < k; ++i) v[i] = uint8_t((uint32_t(o[i]) * L.imax) >> 16);
    } else if (r.bOff) {
        memset(v, 255, k);
    } else {
        uint16_t bph = uint16_t(r.bph);
        wavePass(o2, k, L.b.shape, bph, uint16_t(r.bstep), r.arg);
        for (uint8_t i = 0; i < k; ++i) v[i] = uint8_t(o2[i] >> 8);
    }
    if (!byB) r.bph += uint32_t(r.bstep) * k;
    const bool mapV = r.thr || r.lo || r.hi != 255;
    const bool full = r.bOff && !(L.flags & lCoupled) && !mapV;
    // the colour wave has no step along the strip: one colour for the whole chunk (Prism's hue, a solid)
    const bool flat = !r.step[0] && !r.wamp[0] && (!r.two || (!r.step[1] && !r.wamp[1])) && !byB;
    const uint8_t kc = flat ? 1 : k;
    if (r.thr && (L.flags & lStretch)) {   // v - thr, stretched back to 0..255 (one multiply per LED)
        const uint32_t g = 65280u / (255u - (r.thr > 254 ? 254 : r.thr));
        for (uint8_t i = 0; i < k; ++i) { const uint32_t q = (uint32_t(qsub8(v[i], r.thr)) * g) >> 8; v[i] = uint8_t(q > 255 ? 255 : q); }
        if (r.lo || r.hi != 255)
            for (uint8_t i = 0; i < k; ++i) v[i] = mapBri(v[i], r.lo, r.hi);
    } else if (mapV)
        for (uint8_t i = 0; i < k; ++i) v[i] = mapBri(qsub8(v[i], r.thr), r.lo, r.hi);
    switch (r.mode) {
        case kHue:   // the hue wheel takes brightness as its value, squared as FastLED does: hsv(h, s, v) is
                     // exactly hsv(h, s, 255) scaled by scale8_video(v, v), so the colour can be shared
            for (uint8_t i = 0; i < kc; ++i) col[i] = hsv(uint8_t((uint32_t(o[i]) * L.imax) >> 16), r.sat, 255);
            if (!full)
                for (uint8_t i = 0; i < k; ++i) v[i] = v[i] == 255 ? 255 : scale8_video(v[i], v[i]);
            break;
        case kP16:
            for (uint8_t i = 0; i < kc; ++i) {
                const uint8_t idx = uint8_t((uint32_t(o[i]) * L.imax) >> 16), hi4 = idx >> 4, lo4 = idx & 0x0F;
                const Rgb c = lo4 ? tab[hi4].lerp(tab[(hi4 + 1) & 0x0F], uint8_t(lo4 << 4)) : tab[hi4];
                col[i] = c;
            }
            break;
        case kBands: {
            const uint32_t M = uint32_t(r.cnt) << 16;
            uint32_t xb = bph0;
            for (uint8_t i = 0; i < kc; ++i) {
                const uint32_t x = byB ? xb : uint32_t(o[i]) * r.cnt;
                if (byB && (xb += r.bd) >= M) xb -= M;
                const uint8_t b = uint8_t(x >> 16), f = uint8_t(x >> 8);
                Rgb c = tab[b];
                if (r.edge && f < r.edge) c = tab[b ? b - 1 : r.cnt - 1].lerp(c, uint8_t((f * r.edgeInv) >> 8));
                col[i] = c;
            }
            if (byB) r.bph = xb;
            break;
        }
        default:
            for (uint8_t i = 0; i < kc; ++i) col[i] = fx.pal->at(uint8_t((uint32_t(o[i]) * L.imax) >> 16));
            break;
    }
    if (flat) fill(col + 1, uint8_t(k - 1), col[0]);
    if (!full)   // brightness 255 everywhere leaves the colours as they are
        for (uint8_t i = 0; i < k; ++i) col[i] = col[i].scaled(v[i]);
}

// px[P..n) = px[0..P), in doubling block copies
void repeat(Rgb* px, uint16_t P, uint16_t n) {
    if (P == 1) { fill(px + 1, uint16_t(n - 1), px[0]); return; }
    for (uint16_t have = P; have < n; have = uint16_t(have * 2))
        memcpy(px + have, px, sizeof(Rgb) * (n - have < have ? n - have : have));
}

void buildUngamma(uint8_t* lut) {   // inverse of the output curve: FastLED originals are authored for raw output
    for (uint16_t v = 0; v < 256; ++v) {
        uint8_t lo = 0, hi = 255;
        while (lo < hi) {
            const uint8_t mid = uint8_t((lo + hi) >> 1);
            if (pgm_read_byte(&kBriCurve[mid]) >= v) hi = mid; else lo = uint8_t(mid + 1);
        }
        lut[v] = v ? lo : 0;
    }
}

// phase per ms x 16 from a speed param; led (LEDs per 100 s) is returned for kLock when wantLed
int32_t speedQ4(const Ctx& c, const Wave& w, uint8_t id, uint16_t step, int32_t lockLed, int32_t& led, bool wantLed) {
    int32_t v = (w.flags & kLock) ? lockLed : val(c, w.speed, id);
    if (!(w.flags & kLock) && (w.flags & kRandSign) && (mix(c.seed ^ (0xA5A5u + id)) & 1)) v = -v;
    if ((w.flags & (kLedSpeed | kLock))) {
        led = v;
        return int32_t((int64_t(v) * step * 10737) >> 26);   // x 16 / 100000 (10737 / 2^26, 0.004 % low) without a soft divide
    }
    led = wantLed && step ? int32_t(int64_t(v) * 100000 / (16 * int32_t(step))) : 0;
    return v;
}

uint16_t stepOf(const Ctx& c, const Wave& w, uint8_t id, uint16_t n) {
    int32_t s = val(c, w.step, id);
    if (w.flags & kLen) {
        if (s < 1) s = 1;
        return uint16_t(w.flags & kStrip ? (65536u * 256u) / (uint32_t(s) * n) : 65536u / uint32_t(s));
    }
    if (w.flags & kStrip) s = s * 256 / int32_t(n);
    return uint16_t(s);   // phase wraps: 32768 (half a cycle per LED) is written as -32768
}

bool moving(const Prm& q) { return q.bpm && q.bpm < 0xFF00u; }

// nothing in the preset changes with time: one frame is the whole effect (Still Gradient, Bulb String)
bool stillPreset(const Preset& p, const Layer* Ls) {
    if (p.temporal != kPlain) return false;
    if (!p.hiTint.isBlack() && (p.hiSpeed || moving(p.hiThr))) return false;
    for (uint8_t l = 0; l < p.count; ++l) {
        const Layer& L = Ls[l];
        if ((L.flags & lSpot) || L.evGapMax) return false;
        for (uint8_t w = 0; w < 3; ++w) {
            const Wave& W = w < 2 ? L.c[w] : L.b;
            if (W.shape == kNone && w) continue;
            if (W.speed.lo || W.speed.hi || moving(W.step) || moving(W.offset) || (W.warpAmp && W.warpSpeed)) return false;
        }
        if (moving(L.arg) || moving(L.lo) || moving(L.hi) || moving(L.thr) || moving(L.edge) || moving(L.sat)) return false;
    }
    return true;
}

// ms to the next event: evGapMin..evGapMax s
int32_t gapMs(Fx& fx, const Layer& L) {
    const uint32_t lo = uint32_t(L.evGapMin) * 1000u, hi = uint32_t(L.evGapMax) * 1000u;
    return int32_t(lo + fx.rng->below(hi > lo ? hi - lo + 1 : 1));
}

// one frame of preset pp into px, with its own state (suite() keeps two)
void draw(Fx& fx, const Preset* pp, State* st, Rgb* const px) {
    Preset p;
    memcpy_P(&p, pp, sizeof p);
    const uint16_t n = fx.n;
    if (!p.count || p.count > kMaxLayers || !n) { fill(px, n, fx.color(0)); return; }
    alignas(Layer) uint8_t lraw[sizeof(Layer) * kMaxLayers];   // filled from PROGMEM, no default construction
    Layer* const Ls = reinterpret_cast<Layer*>(lraw);
    memcpy_P(Ls, p.layers, sizeof(Layer) * p.count);

    const bool fresh = !st->init;
    if (fresh) {
        st->init = 1;
        st->still = stillPreset(p, Ls);
        for (uint8_t l = 0; l < p.count; ++l) {
            LState& s = st->L[l];
            s.seed = fx.rng->next();
            s.bands = (mix(s.seed ^ 0xB4u) & 255u) < Ls[l].bandsChance;
            s.rev = (Ls[l].flags & lRandDir) && (mix(s.seed ^ 0x5EEu) & 1u);
            if (Ls[l].evGapMax) s.evLeft = gapMs(fx, Ls[l]) / 2;   // the first event comes sooner
        }
    }
    if ((p.flags & fUngamma) && !st->ugReady) { buildUngamma(st->ug); st->ugReady = 1; }

    Ctx c{&p, fx.now, 0, fx.intensity};
    const int32_t dt = fx.dt;

    // ---- resolve the layers, advance their motion
    Res R[kMaxLayers];
    bool anyWave = false;
    for (uint8_t l = 0; l < p.count; ++l) {
        const Layer& L = Ls[l];
        LState& s = st->L[l];
        Res& r = R[l];
        // events: wait, then swell in and out (or flash and fall); each one draws new random numbers
        uint8_t env = 255, evX = 255;
        if (L.evGapMax) {
            if (!s.evOn && (s.evLeft -= dt) <= 0) {
                s.evOn = 1;
                s.evAge = 0;
                s.seed = fx.rng->next();
                s.fresh = 1;
                s.accB = 0;
                memset(s.accS, 0, sizeof s.accS);
                memset(s.remS, 0, sizeof s.remS);
            } else if (s.evOn && (s.evAge += uint32_t(dt)) >= L.evLen) {
                s.evOn = 0;
                s.evLeft = gapMs(fx, L);
            }
            if (!s.evOn) env = 0;
            else {
                const uint8_t x = evX = uint8_t(L.evLen ? (s.evAge << 8) / L.evLen : 255);
                if (L.flags & lFlash) { const uint8_t f = uint8_t(255 - x); env = scale8(f, f); }
                else { const int16_t b = int16_t(sin8(uint8_t(x >> 1))) - 128; env = uint8_t(b <= 0 ? 0 : b >= 127 ? 255 : b * 2); }
            }
        }
        r.off = env == 0;
        c.seed = s.seed;
        int32_t led0 = 0, led = 0;
        r.mode = s.bands ? uint8_t(kBands) : L.mode;
        const uint8_t all = fx.pal->cleanCount() ? fx.pal->cleanCount() : 1;
        r.cnt = L.cap ? L.cap : all;   // a cap above the palette's colours pads with black
        if (r.cnt > 16) r.cnt = 16;
        r.two = L.c[1].shape != kNone;
        for (uint8_t w = 0; w < (r.two ? 2 : 1); ++w) {
            const Wave& W = L.c[w];
            const uint8_t base = uint8_t(w * 3);
            r.step[w] = stepOf(c, W, uint8_t(pC0Step + base), n);
            if ((W.flags & kWhole) && r.step[w]) {   // whole bands: the cycle is a whole number of LEDs per colour
                uint32_t wid = (65536u / r.step[w]) / r.cnt;
                if (!wid) wid = 1;
                r.step[w] = uint16_t(65536u / (wid * r.cnt));
            }
            const int32_t sp = speedQ4(c, W, uint8_t(pC0Speed + base), r.step[w], 0, led, !w && (L.b.flags & kLock));
            if (!w) led0 = led;
            s.accC[w] += uint32_t(dt * sp);
            r.ph[w] = uint16_t((s.accC[w] >> 4) + uint32_t(val(c, W.offset, uint8_t(pC0Off + base))));
            int32_t amp = W.warpAmp;
            if (amp && (p.ixMask & M(uint8_t(pC0Step + base)))) amp = ixScale(c, amp);
            r.wamp[w] = amp;
            r.wstep[w] = W.warpStep;
            s.accW[w] += uint32_t(dt * W.warpSpeed);
            r.wph[w] = uint16_t(s.accW[w] >> 4);
        }
        r.bstep = stepOf(c, L.b, pBStep, n);
        r.bspeed = speedQ4(c, L.b, pBSpeed, uint16_t(r.bstep), led0, led, false);
        // one colour per brightness cycle: the counter lives modulo whole band cycles, so its wrap never changes the colours
        const bool byB = r.mode == kBands && (L.flags & lBandsB) && !(L.flags & lSpot);
        if (byB) {
            const int64_t M = int64_t(r.cnt) << 20;
            int64_t a = (int64_t(s.accB) + int64_t(dt) * r.bspeed) % M;
            s.accB = uint32_t(a < 0 ? a + M : a);
        } else {
            s.accB += uint32_t(dt * r.bspeed);
        }
        const int32_t boff = val(c, L.b.offset, pBOff);
        r.bph = (s.accB >> 4) + uint32_t(boff);
        r.arg = u16c(val(c, L.arg, pArg));
        r.lo = int16_t(u8c(val(c, L.lo, pLo)));
        r.hi = int16_t(u8c(val(c, L.hi, pHi)));
        r.thr = u8c(val(c, L.thr, pThr));
        r.edge = u8c(val(c, L.edge, pEdge));
        r.edgeInv = r.edge && r.mode == kBands ? uint16_t(65280u / r.edge) : 0;
        r.sat = u8c(val(c, L.sat, pSat));
        if (L.flags & lGrow) r.thr = uint8_t(255 - scale8(uint8_t(255 - r.thr), evX));
        if (env != 255) {
            r.lo = int16_t(scale8(uint8_t(r.lo), env));
            r.hi = int16_t(scale8(uint8_t(r.hi), env));
        }
        r.bOff = L.b.shape == kNone || ((L.flags & lBrightOnly) && !fx.pal->bright());
        if (!(L.flags & lSpot)) {
            anyWave = true;
            const int64_t brev = s.rev ? int64_t(n - 1) * r.bstep : 0;
            if (s.rev) {   // walk the strip from the far end
                for (uint8_t w = 0; w < 2; ++w) {
                    r.ph[w] = uint16_t(r.ph[w] + uint32_t(n - 1) * r.step[w]);
                    r.step[w] = uint16_t(0u - r.step[w]);
                }
                r.bph += uint32_t(brev);
                r.bstep = -r.bstep;
            }
            if (byB) {   // the same walk, kept inside one band cycle
                const int64_t M = int64_t(r.cnt) << 16;
                const int64_t b = (int64_t(s.accB >> 4) + boff + brev) % M;
                r.bph = uint32_t(b < 0 ? b + M : b);
                const int32_t d = int32_t(r.bstep % int32_t(M));
                r.bd = uint32_t(d < 0 ? d + int32_t(M) : d);
            }
        }
    }
    c.seed = mix(st->L[0].seed ^ 0x51u);   // the preset's own numbers draw from their own seed

    // the picture repeats every P LEDs (Solid: 1, Railway: 2): draw P, copy the rest
    uint8_t period = 0;
    if (p.temporal == kPlain && !(p.flags & fMirror) && p.hiTint.isBlack()) {
        for (uint8_t P = 1; P <= 16 && !period; ++P) {
            bool ok = true;
            for (uint8_t l = 0; l < p.count && ok; ++l) {
                const Res& r = R[l];
                if ((Ls[l].flags & lSpot) || r.off) continue;
                const bool bOn = !r.bOff && !(Ls[l].flags & lCoupled);
                ok = !r.wamp[0] && !uint16_t(r.step[0] * P) && (!r.two || (!r.wamp[1] && !uint16_t(r.step[1] * P))) &&
                     (!bOn || !uint16_t(r.bstep * P)) && !(r.mode == kBands && (Ls[l].flags & lBandsB));
            }
            if (ok) period = P;
        }
    }

    // ---- trail: fade what is there by the half-life
    const uint8_t tmode = p.temporal;
    uint8_t smoothW = 255;
    int32_t hl = 1;
    if (tmode == kTrail) {
        // fade in fixed 20 ms steps, as the originals do: each step rounds down, so a fixed step count per second
        // keeps the faint end of the trail the same at any frame rate
        constexpr uint32_t kTrailMs = 20;
        hl = val(c, p.tval, pTVal);
        if (hl < 1) hl = 1;
        st->trailAcc += uint32_t(dt);
        if (st->trailAcc >= kTrailMs) {
            uint32_t steps = st->trailAcc / kTrailMs;
            st->trailAcc -= steps * kTrailMs;
            if (steps > 8) steps = 8;   // a stall: under-fade rather than spend the frame fading
            const uint32_t e = (kTrailMs << 8) / uint32_t(hl);
            const uint32_t k = (e >> 8) >= 9 ? 0 : ((256u >> (e >> 8)) * exp2frac(e & 255u)) >> 8;
            if (!k) fill(px, n, Rgb());
            else
                for (; steps; --steps)
                    for (uint16_t i = 0; i < n; ++i) px[i] = px[i].scaled(uint8_t(k - 1));
        }
    } else if (tmode == kSmooth) {
        smoothW = u8c(val(c, p.tval, pTVal));
    }

    // ---- wave layers, in chunks of LEDs: each layer's colours, the blend, then the finish per LED
    if (anyWave) {
        const bool hiOn = !p.hiTint.isBlack(), tintOn = !p.tint.isBlack(), ug = p.flags & fUngamma;
        const bool floorOn = !p.floor.isBlack();
        const bool plain = !hiOn && !tintOn && !floorOn && !ug && tmode == kPlain;
        st->accHi += uint32_t(dt * p.hiSpeed);
        uint16_t hiPh = uint16_t(st->accHi >> 4);
        const uint8_t hiThr = hiOn ? u8c(val(c, p.hiThr, pHiThr)) : 0;
        const uint16_t m = period && period < n ? period : (p.flags & fMirror) ? uint16_t((n + 1) / 2) : n;
        // per layer: its clean colours (bands) or 16 colours (kP16), read once per frame
        alignas(Rgb) uint8_t traw[kMaxLayers * 16 * sizeof(Rgb)];
        Rgb (*const tab)[16] = reinterpret_cast<Rgb (*)[16]>(traw);
        for (uint8_t l = 0; l < p.count; ++l) {
            if (Ls[l].flags & lSpot) continue;
            if (R[l].mode == kBands)
                for (uint8_t q = 0; q < R[l].cnt; ++q) tab[l][q] = band(fx, q);
            else if (R[l].mode == kP16)
                for (uint8_t q = 0; q < 16; ++q) tab[l][q] = Rgb(uint32_t(pgm_read_dword(Ls[l].p16 + q)));
        }
        alignas(Rgb) uint8_t craw[2 * kChunk * sizeof(Rgb)];   // scratch, never read before written
        Rgb* const acc = reinterpret_cast<Rgb*>(craw);
        Rgb* const col = acc + kChunk;
        for (uint16_t i0 = 0; i0 < m; i0 = uint16_t(i0 + kChunk)) {
            const uint8_t k = uint8_t(m - i0 < kChunk ? m - i0 : kChunk);
            Rgb* const out = plain ? px + i0 : acc;
            bool first = true;
            for (uint8_t l = 0; l < p.count; ++l) {
                if ((Ls[l].flags & lSpot) || R[l].off) continue;
                if (first && p.blend != kAdd) {
                    layerChunk(fx, Ls[l], R[l], tab[l], out, k);
                    first = false;
                    continue;
                }
                if (first) for (uint8_t i = 0; i < k; ++i) out[i] = p.back;
                first = false;
                layerChunk(fx, Ls[l], R[l], tab[l], col, k);
                switch (p.blend) {
                    case kAvg: for (uint8_t i = 0; i < k; ++i) out[i] = Rgb(avg8(out[i].r, col[i].r), avg8(out[i].g, col[i].g), avg8(out[i].b, col[i].b)); break;
                    case kAdd: for (uint8_t i = 0; i < k; ++i) out[i].add(col[i]); break;
                    case kMax: for (uint8_t i = 0; i < k; ++i) out[i] = maxOf(out[i], col[i]); break;
                    default: memcpy(out, col, sizeof(Rgb) * k); break;
                }
            }
            if (first) fill(out, k, p.back);   // every layer waits for its event
            if (plain) continue;
            for (uint8_t i = 0; i < k; ++i) {
                Rgb a = acc[i];
                if (hiOn) {
                    const uint8_t thr = qadd8(hiThr, scale8(sin8(uint8_t(hiPh >> 8)), p.hiAmp));
                    hiPh = uint16_t(hiPh + p.hiStep);
                    const uint8_t light = uint8_t(scale8(a.r, 85) + scale8(a.g, 85) + scale8(a.b, 85));
                    if (light > thr) {
                        const uint32_t o = light - thr;
                        a.add(Rgb(u8c(int32_t(o * p.hiTint.r)), u8c(int32_t(o * p.hiTint.g)), u8c(int32_t(o * p.hiTint.b))));
                    }
                }
                if (tintOn) a = Rgb(scale8(a.r, p.tint.r), scale8(a.g, p.tint.g), scale8(a.b, p.tint.b));
                if (floorOn) a = maxOf(a, p.floor);
                if (ug) a = Rgb(st->ug[a.r], st->ug[a.g], st->ug[a.b]);
                Rgb& o = px[i0 + i];
                o = tmode == kSmooth ? o.lerp(a, smoothW) : tmode == kTrail ? maxOf(o, a) : a;
            }
        }
        if (period && period < n) repeat(px, period, n);
        else if (p.flags & fMirror)
            for (uint16_t i = m; i < n; ++i) px[i] = px[n - 1 - i];
    }

    // ---- dots
    for (uint8_t l = 0; l < p.count; ++l) {
        const Layer& L = Ls[l];
        if (!(L.flags & lSpot)) continue;
        LState& s = st->L[l];
        Res& r = R[l];
        if (r.off) continue;
        const bool restart = fresh || s.fresh;
        s.fresh = 0;
        const uint8_t cnt = L.spots > kMaxSpots ? kMaxSpots : L.spots;
        const uint8_t div = L.spotDiv ? L.spotDiv : 1;
        const uint16_t wid = uint16_t(r.arg >> 8 ? r.arg >> 8 : 1);
        for (uint8_t k = 0; k < cnt; ++k) {
            const int32_t num = dt * r.bspeed * int32_t(div + k) + s.remS[k];
            s.accS[k] += uint32_t(num / div);
            s.remS[k] = num % div;
            const uint16_t ph = uint16_t((s.accS[k] >> 4) + (r.bph - (s.accB >> 4)));   // + the offset only
            const uint16_t pos = uint16_t((uint32_t(shape(L.b.shape, ph, 0)) * (n - 1) + 32768u) >> 16);
            if (restart) s.prevS[k] = pos;
            int32_t a = s.prevS[k] < pos ? s.prevS[k] : pos, b = s.prevS[k] < pos ? pos : s.prevS[k];
            // a jump over several LEDs: the LED the dot left dt ago would already have faded, so brightness falls
            // along the span by the trail's half-life (eq: half-lives per LED from the head, Q16)
            const uint32_t span = uint32_t(b - a);
            const uint32_t eq = tmode == kTrail && span > 1 ? (uint32_t(dt) << 16) / (span * uint32_t(hl)) : 0;
            a -= (wid - 1) / 2;
            b += wid / 2;
            if (a < 0) a = 0;
            if (b > n - 1) b = n - 1;
            for (int32_t j = a; j <= b; ++j) {
                const uint16_t cph = uint16_t(r.ph[0] + uint32_t(j) * r.step[0] + uint32_t(k) * uint16_t(L.spotHue));
                uint8_t idx;
                uint32_t bri = uint32_t(r.hi);
                if (eq) {
                    const int32_t d0 = pos >= s.prevS[k] ? int32_t(pos) - j : j - int32_t(pos);   // LEDs behind the head
                    const uint32_t d = uint32_t(d0 < 0 ? 0 : d0 > int32_t(span) ? int32_t(span) : d0);
                    const uint32_t e = (d * eq) >> 8;   // Q8 half-lives
                    bri = (e >> 8) >= 9 ? 0 : (bri * (((256u >> (e >> 8)) * exp2frac(e & 255u)) >> 8)) >> 8;
                }
                const Rgb col = colourAt(fx, L, r, shape(L.c[0].shape, cph, 0), idx).scaled(uint8_t(bri));
                px[j] = maxOf(px[j], col);
            }
            s.prevS[k] = pos;
        }
    }
}

}  // namespace

void run(Fx& fx, const Preset* pp) {
    State* st = fx.alloc<State>();
    if (!st) { fill(fx.px, fx.n, fx.color(0)); return; }
    draw(fx, pp, st, fx.px);
    fx.still = st->still;
}

void suite(Fx& fx, const Act* acts, uint8_t count, uint16_t fadeMs) {
    struct Seq { uint32_t t; uint8_t cur, slot; };
    Seq* q = fx.alloc<Seq>();
    State* st = fx.alloc<State>(2);
    Rgb* nb = fx.alloc<Rgb>(fx.n);   // the next act, while it fades in
    if (!q || !st || !nb || !count) { fill(fx.px, fx.n, fx.color(0)); return; }
    Act a, b;
    memcpy_P(&a, acts + q->cur, sizeof a);
    const uint8_t nx = uint8_t((q->cur + 1) % count);
    memcpy_P(&b, acts + nx, sizeof b);
    q->t += fx.dt;
    const uint32_t hold = uint32_t(a.sec) * 1000u;
    draw(fx, a.p, &st[q->slot], fx.px);
    if (q->t <= hold) return;
    State& sb = st[q->slot ^ 1];
    if (q->t - fx.dt <= hold) memset(&sb, 0, sizeof sb);   // the next act starts fresh
    draw(fx, b.p, &sb, nb);
    const uint32_t in = q->t - hold;
    if (in >= fadeMs) {   // the next act takes over, its own last frame in front
        memcpy(fx.px, nb, sizeof(Rgb) * fx.n);
        q->cur = nx;
        q->slot ^= 1;
        q->t = 0;
        return;
    }
    const uint8_t w = uint8_t((in << 8) / (uint32_t(fadeMs) + 1));
    for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = fx.px[i].lerp(nb[i], w);
}

}  // namespace harm
