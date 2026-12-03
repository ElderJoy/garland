// Harmonic engine renderer (fx/harmonic.h). Per frame: resolve every number, advance the motion
// accumulators, then one pass over the LEDs with all wave layers, then the dots.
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
    uint16_t prevS[kMaxSpots];
    uint8_t bands, rev;
};

struct State {
    uint32_t trailAcc, accHi;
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
    bool two, bOff;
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
    const int32_t ref = 128 + c.p->ixA;
    if (f < 1) f = 1;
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

Rgb colourAt(const Fx& fx, const Layer& L, const Res& r, uint16_t out, uint8_t& idx) {
    idx = uint8_t((uint32_t(out) * L.imax) >> 16);
    switch (r.mode) {
        case kHue: return hsv(idx, r.sat, 255);
        case kP16: return pal16(L.p16, idx);
        case kBands: {
            const uint32_t x = (L.flags & lBandsB) ? r.bph % (uint32_t(r.cnt) << 16) : uint32_t(out) * r.cnt;
            const uint16_t k = uint16_t(x >> 16);
            const uint8_t f = uint8_t(x >> 8);
            const Rgb a = fx.pal->clean(k);
            if (!r.edge || f >= r.edge) return a;
            return a.lerp(fx.pal->clean(uint16_t(k + 1 == r.cnt ? 0 : k + 1)), uint8_t((f * r.edgeInv) >> 8));
        }
        default: return fx.color(idx);
    }
}

Rgb maxOf(Rgb a, Rgb b) { return Rgb(a.r > b.r ? a.r : b.r, a.g > b.g ? a.g : b.g, a.b > b.b ? a.b : b.b); }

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

// phase per ms x 16 from a speed param; led (LEDs per 100 s) is returned for kLock
int32_t speedQ4(const Ctx& c, const Wave& w, uint8_t id, uint16_t step, int32_t lockLed, int32_t& led) {
    int32_t v = (w.flags & kLock) ? lockLed : val(c, w.speed, id);
    if (!(w.flags & kLock) && (w.flags & kRandSign) && (mix(c.seed ^ (0xA5A5u + id)) & 1)) v = -v;
    if ((w.flags & (kLedSpeed | kLock))) {
        led = v;
        return int32_t(int64_t(v) * step * 16 / 100000);
    }
    led = step ? int32_t(int64_t(v) * 100000 / (16 * int32_t(step))) : 0;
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

}  // namespace

void run(Fx& fx, const Preset* pp) {
    Preset p;
    memcpy_P(&p, pp, sizeof p);
    State* st = fx.alloc<State>();
    const uint16_t n = fx.n;
    if (!st || !p.count || p.count > kMaxLayers || !n) { fill(fx.px, n, fx.color(0)); return; }
    Layer Ls[kMaxLayers];
    memcpy_P(Ls, p.layers, sizeof(Layer) * p.count);

    if (fx.call == 0)
        for (uint8_t l = 0; l < p.count; ++l) {
            LState& s = st->L[l];
            s.seed = fx.rng->next();
            s.bands = (mix(s.seed ^ 0xB4u) & 255u) < Ls[l].bandsChance;
            s.rev = (Ls[l].flags & lRandDir) && (mix(s.seed ^ 0x5EEu) & 1u);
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
        c.seed = s.seed;
        int32_t led0 = 0, led = 0;
        r.two = L.c[1].shape != kNone;
        for (uint8_t w = 0; w < (r.two ? 2 : 1); ++w) {
            const Wave& W = L.c[w];
            const uint8_t base = uint8_t(w * 3);
            r.step[w] = stepOf(c, W, uint8_t(pC0Step + base), n);
            const int32_t sp = speedQ4(c, W, uint8_t(pC0Speed + base), r.step[w], 0, led);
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
        r.bspeed = speedQ4(c, L.b, pBSpeed, uint16_t(r.bstep), led0, led);
        s.accB += uint32_t(dt * r.bspeed);
        r.bph = (s.accB >> 4) + uint32_t(val(c, L.b.offset, pBOff));
        r.arg = u16c(val(c, L.arg, pArg));
        r.lo = int16_t(u8c(val(c, L.lo, pLo)));
        r.hi = int16_t(u8c(val(c, L.hi, pHi)));
        r.thr = u8c(val(c, L.thr, pThr));
        r.edge = u8c(val(c, L.edge, pEdge));
        r.edgeInv = r.edge ? uint16_t(65280u / r.edge) : 0;
        r.sat = u8c(val(c, L.sat, pSat));
        r.mode = s.bands ? uint8_t(kBands) : L.mode;
        const uint8_t all = fx.pal->cleanCount() ? fx.pal->cleanCount() : 1;
        r.cnt = L.cap && L.cap < all ? L.cap : all;
        r.bOff = L.b.shape == kNone || ((L.flags & lBrightOnly) && !fx.pal->bright());
        if (!(L.flags & lSpot)) {
            anyWave = true;
            if (s.rev) {   // walk the strip from the far end
                for (uint8_t w = 0; w < 2; ++w) {
                    r.ph[w] = uint16_t(r.ph[w] + uint32_t(n - 1) * r.step[w]);
                    r.step[w] = uint16_t(0u - r.step[w]);
                }
                r.bph += uint32_t(n - 1) * uint32_t(r.bstep);
                r.bstep = -r.bstep;
            }
        }
    }
    c.seed = 0;

    // nothing varies along the strip (Solid): draw one LED, copy it
    bool uniform = p.temporal == kPlain && !(p.flags & fMirror) && (p.hiTint.isBlack() || !p.hiStep);
    for (uint8_t l = 0; l < p.count && uniform; ++l) {
        const Res& r = R[l];
        if (Ls[l].flags & lSpot) continue;
        uniform = !r.step[0] && !r.wamp[0] && (!r.two || (!r.step[1] && !r.wamp[1])) &&
                  (r.bOff || !r.bstep || (Ls[l].flags & lCoupled));
    }

    // ---- trail: fade what is there by the half-life
    const uint8_t tmode = p.temporal;
    uint8_t smoothW = 255;
    if (tmode == kTrail) {
        int32_t hl = val(c, p.tval, pTVal);
        if (hl < 1) hl = 1;
        st->trailAcc += uint32_t(dt);
        const uint32_t e = (st->trailAcc << 8) / uint32_t(hl);
        if (e >= 4) {
            const uint32_t k = (e >> 8) >= 9 ? 0 : ((256u >> (e >> 8)) * exp2frac(e & 255u)) >> 8;
            for (uint16_t i = 0; i < n; ++i) fx.px[i] = k ? fx.px[i].scaled(uint8_t(k - 1)) : Rgb();
            st->trailAcc = 0;
        }
    } else if (tmode == kSmooth) {
        smoothW = u8c(val(c, p.tval, pTVal));
    }

    // ---- wave layers, one pass over the LEDs
    if (anyWave) {
        const bool hiOn = !p.hiTint.isBlack(), tintOn = !p.tint.isBlack(), ug = p.flags & fUngamma;
        st->accHi += uint32_t(dt * p.hiSpeed);
        uint16_t hiPh = uint16_t(st->accHi >> 4);
        const uint8_t hiThr = hiOn ? u8c(val(c, p.hiThr, pHiThr)) : 0;
        const uint16_t m = uniform ? 1 : (p.flags & fMirror) ? uint16_t((n + 1) / 2) : n;
        const bool floorOn = !p.floor.isBlack();
        for (uint16_t i = 0; i < m; ++i) {
            Rgb acc = p.back;
            bool first = true;
            for (uint8_t l = 0; l < p.count; ++l) {
                const Layer& L = Ls[l];
                if (L.flags & lSpot) continue;
                Res& r = R[l];
                uint16_t out = 0;
                for (uint8_t w = 0; w < (r.two ? 2 : 1); ++w) {
                    uint16_t stp = r.step[w];
                    if (r.wamp[w]) {
                        r.wph[w] = uint16_t(r.wph[w] + r.wstep[w]);
                        stp = uint16_t(stp + ((int32_t(sin16(r.wph[w])) * r.wamp[w]) >> 15));
                    }
                    const uint16_t o = shape(L.c[w].shape, r.ph[w], r.arg);
                    out = w ? uint16_t((uint32_t(out) + o) >> 1) : o;
                    r.ph[w] = uint16_t(r.ph[w] + stp);
                }
                uint8_t idx = uint8_t((uint32_t(out) * L.imax) >> 16);
                uint8_t v = (L.flags & lCoupled) ? idx : r.bOff ? 255 : uint8_t(shape(L.b.shape, uint16_t(r.bph), r.arg) >> 8);
                v = qsub8(v, r.thr);
                const uint8_t bri = uint8_t(r.lo + (int32_t(v) * (r.hi - r.lo)) / 255);
                // the hue wheel takes brightness as HSV value (squared, as FastLED does)
                Rgb col = r.mode == kHue ? hsv(idx, r.sat, bri) : colourAt(fx, L, r, out, idx).scaled(bri);
                r.bph += uint32_t(r.bstep);
                if (first && p.blend != kAdd) acc = col;
                else if (p.blend == kAvg) acc = Rgb(avg8(acc.r, col.r), avg8(acc.g, col.g), avg8(acc.b, col.b));
                else if (p.blend == kAdd) acc.add(col);
                else if (p.blend == kMax) acc = maxOf(acc, col);
                else acc = col;
                first = false;
            }
            if (hiOn) {
                const uint8_t thr = qadd8(hiThr, scale8(sin8(uint8_t(hiPh >> 8)), p.hiAmp));
                hiPh = uint16_t(hiPh + p.hiStep);
                const uint8_t light = uint8_t(scale8(acc.r, 85) + scale8(acc.g, 85) + scale8(acc.b, 85));
                if (light > thr) {
                    const uint32_t o = light - thr;
                    acc.add(Rgb(u8c(int32_t(o * p.hiTint.r)), u8c(int32_t(o * p.hiTint.g)), u8c(int32_t(o * p.hiTint.b))));
                }
            }
            if (tintOn) acc = Rgb(scale8(acc.r, p.tint.r), scale8(acc.g, p.tint.g), scale8(acc.b, p.tint.b));
            if (floorOn) acc = maxOf(acc, p.floor);
            if (ug) acc = Rgb(st->ug[acc.r], st->ug[acc.g], st->ug[acc.b]);
            Rgb& px = fx.px[i];
            px = tmode == kSmooth ? px.lerp(acc, smoothW) : tmode == kTrail ? maxOf(px, acc) : acc;
        }
        if (uniform) fill(fx.px + 1, uint16_t(n - 1), fx.px[0]);
        else if (p.flags & fMirror)
            for (uint16_t i = m; i < n; ++i) fx.px[i] = fx.px[n - 1 - i];
    }

    // ---- dots
    for (uint8_t l = 0; l < p.count; ++l) {
        const Layer& L = Ls[l];
        if (!(L.flags & lSpot)) continue;
        LState& s = st->L[l];
        Res& r = R[l];
        const uint8_t cnt = L.spots > kMaxSpots ? kMaxSpots : L.spots;
        const uint8_t div = L.spotDiv ? L.spotDiv : 1;
        const uint16_t wid = uint16_t(r.arg >> 8 ? r.arg >> 8 : 1);
        for (uint8_t k = 0; k < cnt; ++k) {
            s.accS[k] += uint32_t(dt * (r.bspeed * (div + k) / div));
            const uint16_t ph = uint16_t((s.accS[k] >> 4) + (r.bph - (s.accB >> 4)));   // + the offset only
            const uint16_t pos = uint16_t((uint32_t(shape(L.b.shape, ph, 0)) * (n - 1) + 32768u) >> 16);
            if (fx.call == 0) s.prevS[k] = pos;
            int32_t a = s.prevS[k] < pos ? s.prevS[k] : pos, b = s.prevS[k] < pos ? pos : s.prevS[k];
            a -= (wid - 1) / 2;
            b += wid / 2;
            if (a < 0) a = 0;
            if (b > n - 1) b = n - 1;
            for (int32_t j = a; j <= b; ++j) {
                const uint16_t cph = uint16_t(r.ph[0] + uint32_t(j) * r.step[0] + uint32_t(k) * uint16_t(L.spotHue));
                uint8_t idx;
                const Rgb col = colourAt(fx, L, r, shape(L.c[0].shape, cph, 0), idx).scaled(uint8_t(r.hi));
                fx.px[j] = maxOf(fx.px[j], col);
            }
            s.prevS[k] = pos;
        }
    }
}

}  // namespace harm
