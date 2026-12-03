// Inchworm 2: green inchworms crawl along the dark strip, eat red berries and turn at the ends.
//
// What the viewer sees: a striped green worm inches along (tail pulls up into a bright hump, head
// stretches forward). A berry swallowed makes it a little longer (never more than 12 LEDs), and a
// bright gulp runs down its body; hungry worms shrink back slowly. At a strip end the head lifts
// and looks around, then the worm folds over smoothly: the bright head glow slides to the other
// end of the body over about a third of a second, no jump. Two worms meeting head-on stop, their
// heads flickering gently, and the shorter one turns back. Rarely a bird shadow (a dim blue band,
// 6 LEDs, ~20 LEDs a second) glides over the strip: worms freeze and dim until it has passed.
//
// Speed = speed of everything. Effect = number of worms (1..3) and berries. Palette = body gradient.
#include "fx/fun.h"

namespace {

int32_t iabs(int32_t v) { return v < 0 ? -v : v; }

struct Worm {
    int32_t tail;      // Q8, along its own direction (0 = the end it started from)
    uint32_t t0;       // start of the current state
    uint32_t fedAt;    // last meal (hungry worms shrink)
    uint32_t gulpAt;   // a bright lump runs from head to tail after a meal
    int32_t l8;        // current length, Q8: grows smoothly towards len
    int32_t a8, b8;    // strip extents drawn last frame, Q8 (the other worms look at these)
    uint8_t len, dir, state, ready;
    uint8_t pi, sp;    // meeting partner / stripe parity shift (keeps stripes still across a turn)
    uint8_t fromMeet;  // this turn follows a head-on stop, not a look around the strip end
    uint16_t phase;    // ms into the current stride
};
struct Leaf {
    int32_t x;
    uint32_t back;     // regrows at this time
    uint8_t on;
};
struct Sky {
    int32_t x;         // bird shadow centre, Q8
    uint32_t next;     // when the next shadow appears
    int8_t dir;
    uint8_t on, ready, dim;   // dim: 255 = normal light, lower = shadowed
};
enum WormState : uint8_t { CRAWL, LOOK, MEET, FOLD };
constexpr uint8_t kMaxWorms = 3, kMaxLeaves = 6;
constexpr uint16_t kStrideMs = 700;
constexpr uint8_t kMaxLen = 12;         // worms never get longer than this
constexpr uint8_t kGrow = 3;            // LEDs per leaf
constexpr uint32_t kHungryMs = 5000;    // no food this long -> one LED shorter
constexpr uint32_t kGulpMs = 900;
constexpr uint32_t kLookMs = 1800;      // looking around at a strip end
constexpr uint32_t kFoldMs = 450;       // the turn: three ~150 ms stages (lift fades, glow slides, new head settles)
constexpr uint32_t kMeetMs = 1800;      // standing head to head
constexpr int32_t kBirdW = 6 * 256;     // shadow width, Q8
constexpr int32_t kBirdSpeed = 20 * 256;   // Q8 per second
}  // namespace

void fxInchworm2(Fx& fx) {
    Worm* w = fx.alloc<Worm>(kMaxWorms);
    Leaf* lf = fx.alloc<Leaf>(kMaxLeaves);
    Sky* sky = fx.alloc<Sky>();
    if (!w || !lf || !sky) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    const uint16_t n = fx.n;
    const uint32_t now = fx.now;
    m8::fill(fx.px, n, Rgb());
    if (n < 6) {   // no room to crawl: a slow green breath
        m8::fill(fx.px, n, fx.color(128).scaled(uint8_t(40 + m8::scale8(m8::sin8(uint8_t(now / 24)), 120))));
        return;
    }
    const int32_t L8 = int32_t(n) * 256;
    uint8_t worms = uint8_t(1 + fx.intensity * 3u / 256u);
    const uint8_t fit = uint8_t(n / 40 > 0 ? n / 40 : 1);
    if (worms > fit) worms = fit;
    uint8_t leaves = uint8_t(1 + fx.intensity * 6u / 256u);
    if (leaves > n / 20) leaves = uint8_t(n / 20);
    const uint8_t baseLen = uint8_t(n >= 40 ? 7 : n / 3 > 2 ? n / 3 : 2);
    uint8_t maxLen = uint8_t(n / 3 > baseLen ? n / 3 : baseLen);
    if (maxLen > kMaxLen) maxLen = kMaxLen;
    if (maxLen < baseLen) maxLen = baseLen;

    // bird shadow: rare, crosses the whole strip once
    if (!sky->ready) { sky->ready = 1; sky->dim = 255; sky->next = now + uint32_t(fx.rng->range(8000, 16000)); }
    if (n >= 24) {
        if (!sky->on && int32_t(now - sky->next) >= 0) {
            sky->on = 1;
            sky->dir = fx.rng->coin() ? 1 : -1;
            sky->x = sky->dir > 0 ? -kBirdW : L8 + kBirdW;
        }
        if (sky->on) {
            sky->x += sky->dir * int32_t(int64_t(kBirdSpeed) * fx.dt / 1000);
            if ((sky->dir > 0 && sky->x > L8 + kBirdW) || (sky->dir < 0 && sky->x < -kBirdW)) {
                sky->on = 0;
                sky->next = now + uint32_t(fx.rng->range(30000, 60000));
            }
        }
    }
    const bool frozen = sky->on;
    {   // the light dims while the shadow is on the strip and comes back after it
        const int32_t step = int32_t(fx.dt) * 255 / (frozen ? 500 : 900) + 1;
        sky->dim = uint8_t(fun::approach(sky->dim, frozen ? 85 : 255, step));
    }

    // leaves (berries)
    for (uint8_t k = 0; k < kMaxLeaves; ++k) {
        Leaf& f = lf[k];
        if (k >= leaves) { f.on = 0; f.back = now; continue; }
        if (!f.on && int32_t(now - f.back) >= 0) {
            f.on = 1;
            f.x = int32_t(fx.rnd(n)) * 256 + 128;
            const Worm& m = w[fx.rnd(worms)];
            if (m.ready && m.state == CRAWL && fx.rnd(3)) {   // mostly in front of a worm, so it finds food
                const int32_t ahead = (m.tail + m.l8) + int32_t(12 + fx.rnd(30)) * 256;
                if (ahead < L8 - 256) f.x = m.dir ? L8 - ahead : ahead;
            }
        }
        if (f.on) fun::blob(fx, f.x, 256, Rgb(255, 20, 0).scaled(uint8_t(170 + m8::scale8(m8::sin8(uint8_t(now / 6 + k * 40)), 85))));
    }

    for (uint8_t i = 0; i < kMaxWorms; ++i) {
        Worm& m = w[i];
        if (i >= worms) { m.ready = 0; continue; }
        if (!m.ready) {
            m.ready = 1;
            m.len = baseLen;
            m.l8 = int32_t(baseLen) * 256;
            m.fedAt = now;
            m.gulpAt = 0;
            m.dir = uint8_t(i & 1);
            m.tail = int32_t(n) * 256 * i / (worms * 2);
            m.phase = uint16_t(fx.rnd(kStrideMs));
            m.state = CRAWL;
            m.sp = 0;
            m.a8 = m.b8 = -1000000;
        }
        if (frozen) {   // the shadow stops every clock of the worm
            m.t0 += fx.dt;
            m.fedAt += fx.dt;
            if (m.gulpAt) m.gulpAt += fx.dt;
        }
        // length eases towards its target; hunger takes one LED at a time
        if (now - m.fedAt > kHungryMs && m.len > baseLen) { --m.len; m.fedAt = now; }
        if (m.len > maxLen) m.len = maxLen;
        const int32_t target = int32_t(m.len) * 256;
        const int32_t dl = int32_t(fx.dt) * 256 / 200;   // ~5 LEDs a second
        m.l8 = m.l8 < target ? (m.l8 + dl > target ? target : m.l8 + dl) : (m.l8 - dl / 4 < target ? target : m.l8 - dl / 4);
        const int32_t L = m.l8;
        const int32_t stride = L / 2 > 4 * 256 ? 4 * 256 : L / 2;
        int32_t gap = 0;        // how far the tail has caught up within this stride
        int32_t reach = 0;      // how far the head has gone
        uint8_t bunch = 0;
        uint8_t fold = 0;       // 0..255 through the turn
        int32_t a = 0, b = 0;

        if (m.state == CRAWL || m.state == MEET) {
            if (m.state == CRAWL && !frozen) {
                m.phase = uint16_t(m.phase + fx.dt);
                while (m.phase >= kStrideMs) { m.phase = uint16_t(m.phase - kStrideMs); m.tail += stride; }
            }
            const uint16_t half = kStrideMs / 2;
            if (m.phase < half) {   // tail pulls up
                const uint8_t e = m8::ease8InOutQuad(uint8_t(m.phase * 255u / half));
                gap = stride * e / 255;
                bunch = e;
            } else {                // head stretches
                const uint8_t e = m8::ease8InOutQuad(uint8_t((m.phase - half) * 255u / half));
                gap = stride;
                reach = stride * e / 255;
                bunch = uint8_t(255 - e);
            }
            if (m.state == CRAWL && !frozen && m.tail + L + stride >= L8) {   // reached the end: look around
                m.state = LOOK;
                m.t0 = now;
                m.phase = 0;
                gap = reach = 0;
                bunch = 0;
            }
        }
        if (m.state == FOLD) {
            // body stays in place; extents slide from the bunched shape to a full-length one with the head end fixed
            const uint32_t t = now - m.t0;
            const uint8_t lin = uint8_t(t >= kFoldMs ? 255 : t * 255u / kFoldMs);
            fold = lin;
            const bool headRight = m.dir == 0;
            const int32_t ta = headRight ? m.b8 - L : m.a8, tb = headRight ? m.b8 : m.a8 + L;
            a = m.a8 + (ta - m.a8) * fold / 255;
            b = m.b8 + (tb - m.b8) * fold / 255;
            bunch = fold < 128 ? uint8_t(fold * 2) : uint8_t((255 - fold) * 2);
            if (!frozen && t >= kFoldMs) {   // done: the old tail end is the new head, same LEDs
                const uint8_t nd = uint8_t(m.dir ^ 1);
                int32_t nt = nd ? L8 - tb : ta;
                if (nt < 0) nt = 0;
                const int32_t oldTail = m.tail;
                m.dir = nd;
                m.tail = nt;
                m.sp = uint8_t(m.sp + (oldTail >> 8) - (nt >> 8));
                m.phase = 0;
                m.state = CRAWL;
                fold = 0;
                bunch = 0;
                a = ta;
                b = tb;
            }
        } else {
            int32_t t8 = m.tail + gap, h8 = m.tail + L + reach;
            if (h8 > L8) h8 = L8;
            if (t8 > h8 - 256) t8 = h8 - 256;
            a = m.dir ? L8 - h8 : t8;
            b = m.dir ? L8 - t8 : h8;   // strip coordinates

            if (m.state == LOOK && !frozen && now - m.t0 > kLookMs) {
                m.state = FOLD; m.t0 = now; m.a8 = a; m.b8 = b; m.fromMeet = 0;
            } else if (m.state == CRAWL && !frozen) {
                // head-on with a worm going the other way: both stop
                for (uint8_t j = 0; j < worms; ++j) {
                    Worm& o = w[j];
                    if (j == i || !o.ready || o.state != CRAWL || o.dir == m.dir) continue;
                    const int32_t d = m.dir ? a - o.b8 : o.a8 - b;   // free space between the two heads
                    if (d > -256 && d < 3 * 256) {
                        m.state = o.state = MEET;
                        m.t0 = o.t0 = now;
                        m.pi = j;
                        o.pi = i;
                        break;
                    }
                }
            } else if (m.state == MEET && !frozen) {
                const Worm& o = w[m.pi];
                if (!o.ready || o.state != MEET) {
                    m.state = CRAWL;
                } else if (now - m.t0 > kMeetMs) {
                    const bool loser = m.len < o.len || (m.len == o.len && i < m.pi);
                    if (loser) { m.state = FOLD; m.t0 = now; m.a8 = a; m.b8 = b; m.fromMeet = 1; }
                    else m.state = CRAWL;
                }
            }
        }

        // eat leaves under the head
        const int32_t head = m.dir ? a : b;
        for (uint8_t k = 0; k < leaves && !frozen; ++k)
            if (lf[k].on && iabs(lf[k].x - (head - (m.dir ? -128 : 128))) < 256) {
                lf[k].on = 0;
                lf[k].back = now + uint32_t(fx.rng->range(3000, 9000));
                m.len = uint8_t(m.len + kGrow < maxLen ? m.len + kGrow : maxLen);
                m.fedAt = now;
                m.gulpAt = now ? now : 1;
            }

        // body: dim tail -> striped body -> bright head; a brighter hump while bunched
        m.a8 = a;
        m.b8 = b;
        const int32_t span = b - a > 0 ? b - a : 1;
        // head lift: in a look the head rises off the strip (dims, neck glows), sways and looks; a turn lets it down again
        const int32_t lookT = int32_t(now - m.t0);
        const uint8_t lift = m.state == LOOK ? uint8_t(lookT >= 450 ? 255 : lookT * 255 / 450) : 255;
        const uint8_t sway = uint8_t(60 + m8::scale8(m8::sin8(uint8_t(now / 5 + i * 60)), 80));
        const uint8_t liftV = uint8_t(255 - m8::scale8(uint8_t(255 - sway), lift));
        const uint8_t neck = m.state == LOOK ? lift : (m.state == FOLD && !m.fromMeet) ? uint8_t(255 - fold) : 0;
        for (int32_t p = a >> 8; p <= (b - 1) >> 8 && p < int32_t(n); ++p) {
            if (p < 0) continue;
            const int32_t lo = a > p * 256 ? a : p * 256, hi = b < (p + 1) * 256 ? b : (p + 1) * 256;
            if (hi <= lo) continue;
            int32_t u = ((lo + hi) / 2 - a) * 255 / span;   // 0 at the left end
            if (!m.dir) u = 255 - u;                          // u: 0 at the head, 255 at the tail
            if (fold) u += (255 - 2 * u) * fold / 255;        // the head end slides over to the other end
            uint8_t v = uint8_t(255 - u * 3 / 4);
            v = m8::scale8(v, ((p + (m.tail >> 8) + m.sp) & 1) ? 150 : 255);   // stripes
            const int32_t hump = 255 - iabs(u - 128) * 4;
            if (hump > 0) v = m8::qadd8(v, m8::scale8(uint8_t(hump), m8::scale8(bunch, 150)));
            if (m.gulpAt && now - m.gulpAt < kGulpMs) {   // swallowed berry travels down the body
                const int32_t g = int32_t((now - m.gulpAt) * 255 / kGulpMs);
                const int32_t d = 255 - iabs(u - g) * 6;
                if (d > 0) { fx.px[p] = fx.px[p].lerp(Rgb(255, 60, 0), uint8_t(d)); continue; }
            }
            // head glow: full at the head end, fading out over a few palette steps (so it can slide along in a turn)
            const uint8_t headW = u < 30 ? 255 : u < 45 ? uint8_t((45 - u) * 17) : 0;
            if (headW) {
                const uint8_t flick = uint8_t(170 + m8::scale8(m8::sin8(uint8_t(now / 9 + i * 70)), 85));   // heads flicker gently
                uint8_t hv = 255;
                if (m.state == LOOK) hv = liftV;
                else if (m.state == MEET) hv = flick;
                else if (m.state == FOLD) hv = uint8_t(255 - m8::scale8(uint8_t(255 - (m.fromMeet ? flick : liftV)), uint8_t(255 - fold)));
                v = uint8_t(v + (int32_t(hv) - v) * headW / 255);
            }
            if (neck && u >= 45 && u < 110) {   // neck glow just behind the head
                const int32_t shape = u < 60 ? (u - 45) * 17 : (110 - u) * 5;
                v = m8::qadd8(v, m8::scale8(uint8_t(shape), m8::scale8(neck, 120)));
            }
            const Rgb c = fx.color(uint8_t(u)).scaled(v);
            fx.px[p] = fx.px[p].lerp(c, uint8_t(hi - lo >= 256 ? 255 : hi - lo));
        }
    }

    if (sky->dim != 255) for (uint16_t i = 0; i < n; ++i) fx.px[i] = fx.px[i].scaled(sky->dim);
    if (sky->on) {   // the shadow itself: a dim blue band with soft edges
        const int32_t hw = kBirdW / 2;
        for (int32_t p = (sky->x - hw) >> 8; p <= (sky->x + hw) >> 8; ++p) {
            if (p < 0 || p >= int32_t(n)) continue;
            const int32_t d = iabs(p * 256 + 128 - sky->x);
            if (d >= hw) continue;
            const uint8_t k = uint8_t(255 - d * 255 / hw);
            fx.px[p].add(Rgb(0, 14, 60).scaled(m8::scale8(k, k)));
        }
    }
}
