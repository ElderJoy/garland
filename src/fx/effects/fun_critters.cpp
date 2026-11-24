// Little creatures: Cat & Mouse, Inchworm, Squishy Ball (our own designs,
// docs/06_ideas_funny_effects.md §2.3, 2.4, 2.10). Positions are Q8 (256 = one LED).
#include "fx/fun.h"

namespace {

int32_t iabs(int32_t v) { return v < 0 ? -v : v; }

// position step for velocity v (Q8 per second) over this frame
int32_t moved(const Fx& fx, int32_t v) { return int32_t(int64_t(v) * fx.dt / 1000); }

// ---------------- Cat & Mouse ----------------

enum ChaseState : uint8_t { PAUSE, CHASE, SKID, TURN, CREEP, SNIFF, FLEE };

struct Chase {
    uint32_t t0;
    int32_t cat, catV, vMouse, hole;
    int32_t mouse[3];
    int8_t dir, catDir;
    uint8_t state, mice, inHole, ready;
};

constexpr int32_t kCatLen = 4 * 256, kTailLen = 2 * 256, kMouseLen = 2 * 256;

void newChase(Fx& fx, Chase& c) {
    const int32_t len = int32_t(fx.n) * 256;
    c.dir = fx.rng->coin() ? 1 : -1;
    c.catDir = c.dir;
    c.mice = uint8_t(1 + fx.intensity * 2u / 255u);
    if (fx.n < 40) c.mice = 1;
    c.inHole = 0;
    c.catV = 0;
    // in "strip" coordinates s = 0 at the start of the run; x = dir > 0 ? s : len - s
    const int32_t s0 = int32_t(fx.n) * 256 * int32_t(fx.rng->range(18, 30)) / 100;
    for (uint8_t k = 0; k < c.mice; ++k) c.mouse[k] = s0 + k * 3 * 256 + int32_t(fx.rnd(256));
    if (fx.rng->chance(64)) {
        // roles swapped: the mice chase the cat off the strip
        c.state = FLEE;
        c.cat = c.mouse[c.mice - 1] + 5 * 256;
        c.hole = -1;
        c.vMouse = len / 3;
    } else {
        c.state = CHASE;
        c.cat = -kCatLen;
        c.hole = len * int32_t(fx.rng->range(65, 85)) / 100;
        c.vMouse = (c.hole - s0) * 1000 / 2200;   // the first mouse reaches the hole in ~2.2 s
    }
    if (c.vMouse < 256) c.vMouse = 256;
    c.t0 = fx.now;
}

int32_t toX(const Fx& fx, int8_t dir, int32_t s) { return dir > 0 ? s : int32_t(fx.n) * 256 - s; }

void drawCat(Fx& fx, int32_t head, int8_t facing, Rgb body) {
    // head at the front, body behind it, a thin dim tail behind the body
    const int32_t back = head - facing * kCatLen;
    const int32_t tailEnd = back - facing * kTailLen;
    fun::span(fx, facing > 0 ? back : head, facing > 0 ? head : back, body);
    fun::blob(fx, head - facing * 128, 256, body.maxBright());
    fun::span(fx, facing > 0 ? tailEnd : back, facing > 0 ? back : tailEnd, body.scaled(50));
}

}  // namespace

// An orange cat chases grey mice; the mice dive into a hole, the cat overshoots, skids, turns
// and creeps back to sniff the hole. Sometimes the mice chase the cat instead.
// Intensity = how soon the next chase starts and 1..3 mice. Palette = the cat's colour.
void fxCatMouse(Fx& fx) {
    Chase* c = fx.alloc<Chase>();
    if (!c) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    const uint16_t n = fx.n;
    const int32_t len = int32_t(n) * 256;
    const uint32_t now = fx.now;
    const uint32_t t = now - c->t0;
    m8::fill(fx.px, n, Rgb(5, 3, 1));   // a faint floor so the hole shows as a dark gap
    if (!c->ready) { c->ready = 1; newChase(fx, *c); }

    const Rgb catC = fx.color(0).maxBright().scaled(200);
    const Rgb mouseC(70, 70, 80);
    const int32_t catTop = c->vMouse * 17 / 10;

    switch (c->state) {
    case CHASE: {
        for (uint8_t k = 0; k < c->mice; ++k) {
            if (c->inHole & (1u << k)) continue;
            c->mouse[k] += moved(fx, c->vMouse + int32_t(m8::sin8(uint8_t(now / 3 + k * 80))) - 128);
            if (c->mouse[k] >= c->hole) c->inHole = uint8_t(c->inHole | (1u << k));
        }
        c->catV += int32_t(fx.dt) * catTop / 900;   // flat out in under a second
        if (c->catV > catTop) c->catV = catTop;
        c->cat += moved(fx, c->catV);
        // it never quite catches the last mouse
        for (uint8_t k = 0; k < c->mice; ++k)
            if (!(c->inHole & (1u << k)) && c->cat > c->mouse[k] - kMouseLen - 128) c->cat = c->mouse[k] - kMouseLen - 128;
        if (c->inHole == (1u << c->mice) - 1 && c->cat > c->hole) { c->state = SKID; c->t0 = now; }
        break;
    }
    case SKID:
        c->catV -= int32_t(fx.dt) * catTop / 500;
        if (c->catV <= 0 || c->cat > len - 256) { c->catV = 0; c->state = TURN; c->t0 = now; }
        c->cat += moved(fx, c->catV);
        break;
    case TURN:
        if (t > 400) { c->catDir = int8_t(-c->dir); c->state = CREEP; c->t0 = now; }
        break;
    case CREEP:
        c->cat -= moved(fx, c->vMouse / 4);
        if (c->cat <= c->hole + 2 * 256) { c->state = SNIFF; c->t0 = now; }
        break;
    case SNIFF:
        if (t > 1800) { c->state = PAUSE; c->t0 = now; }
        break;
    case FLEE:
        c->catV = fun::approach(c->catV, c->vMouse * 3 / 2, int32_t(fx.dt) * c->vMouse / 400 + 1);
        c->cat += moved(fx, c->catV);
        for (uint8_t k = 0; k < c->mice; ++k) {
            const int32_t stop = len - (c->mice - k) * 3 * 256;
            c->mouse[k] = c->mouse[k] + moved(fx, c->vMouse) < stop ? c->mouse[k] + moved(fx, c->vMouse) : stop;
        }
        if (c->cat > len + kCatLen + kTailLen && t > 2500) { c->state = PAUSE; c->t0 = now; }
        break;
    default:   // PAUSE
        if (t > 600u + uint32_t(255 - fx.intensity) * 12u) newChase(fx, *c);
        break;
    }

    fx.busy = c->state != PAUSE;   // rotation waits for the chase to finish

    // hole: dark gap with a dim rim
    if (c->hole >= 0) {
        const int32_t hx = toX(fx, c->dir, c->hole);
        fun::blob(fx, hx, 3 * 256, Rgb());
        fun::blob(fx, hx - 2 * 256, 256, Rgb(40, 22, 8));
        fun::blob(fx, hx + 2 * 256, 256, Rgb(40, 22, 8));
        // a mouse peeks out of the hole while the cat is gone or sniffing
        if ((c->state == PAUSE || c->state == SNIFF) && ((now / 350) % 4) == 1) fun::blob(fx, hx, 256, mouseC.scaled(160));
    }
    const bool fading = c->state == PAUSE && c->hole >= 0;
    for (uint8_t k = 0; k < c->mice; ++k) {
        if (c->inHole & (1u << k)) continue;
        if (c->state == PAUSE && c->hole < 0) continue;
        const int32_t x = toX(fx, c->dir, c->mouse[k]);
        fun::blob(fx, x - c->dir * kMouseLen / 2, kMouseLen, mouseC);
        fun::blob(fx, x - c->dir * 128, 256, Rgb(120, 110, 120));   // nose
    }
    if (c->state == PAUSE && (c->hole < 0 || t >= 600)) return;
    const int32_t cx = toX(fx, c->dir, c->cat);
    Rgb body = catC;
    if (fading) body = body.scaled(uint8_t(t < 600 ? 255 - t * 255 / 600 : 0));
    if (c->state == SNIFF) body = body.scaled(uint8_t(160 + m8::scale8(m8::sin8(uint8_t(now / 2)), 95)));
    if (c->state == SKID && c->catV > catTop / 4) fun::blob(fx, cx - c->dir * kCatLen / 2, kCatLen + 512, Rgb(150, 150, 150), true);
    drawCat(fx, cx, int8_t(c->catDir * c->dir > 0 ? c->dir : -c->dir), body);
}

// ---------------- Inchworm ----------------

namespace {
struct Worm {
    int32_t tail;      // Q8, along its own direction (0 = the end it started from)
    uint32_t t0;
    uint32_t fedAt;    // last meal (hungry worms shrink)
    uint32_t gulpAt;   // a bright lump runs from head to tail after a meal
    int32_t l8;        // current length, Q8: grows smoothly towards len
    uint8_t len, dir, state, ready;
    uint16_t phase;    // ms into the current stride
};
struct Leaf {
    int32_t x;
    uint32_t back;     // regrows at this time
    uint8_t on;
};
enum WormState : uint8_t { CRAWL, LOOK };
constexpr uint8_t kMaxWorms = 3, kMaxLeaves = 6;
constexpr uint16_t kStrideMs = 700;
constexpr uint8_t kMaxLen = 40;
constexpr uint8_t kGrow = 3;            // LEDs per leaf
constexpr uint32_t kHungryMs = 5000;    // no food this long → one LED shorter
constexpr uint32_t kGulpMs = 900;
}  // namespace

// Green inchworms: the tail pulls up into a bright hump, then the head stretches forward. They eat
// red berries and grow 3 LEDs per berry (a bright gulp runs down the body), shrink again when hungry,
// stop at the ends to look around and turn back. New berries tend to grow in front of a worm.
// Intensity = number of worms (1..3) and leaves. Palette = body gradient.
void fxInchworm(Fx& fx) {
    Worm* w = fx.alloc<Worm>(kMaxWorms);
    Leaf* lf = fx.alloc<Leaf>(kMaxLeaves);
    if (!w || !lf) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    const uint16_t n = fx.n;
    const uint32_t now = fx.now;
    m8::fill(fx.px, n, Rgb());
    if (n < 6) {   // no room to crawl: a slow green breath
        m8::fill(fx.px, n, fx.color(128).scaled(uint8_t(40 + m8::scale8(m8::sin8(uint8_t(now / 24)), 120))));
        return;
    }
    const int32_t L8 = int32_t(n) * 256;
    uint8_t worms = uint8_t(1 + fx.intensity * 2u / 255u);
    const uint8_t fit = uint8_t(n / 40 > 0 ? n / 40 : 1);
    if (worms > fit) worms = fit;
    uint8_t leaves = uint8_t(1 + fx.intensity * 5u / 255u);
    if (leaves > n / 20) leaves = uint8_t(n / 20);
    const uint8_t baseLen = uint8_t(n >= 40 ? 7 : n / 3 > 2 ? n / 3 : 2);
    const uint8_t maxLen = uint8_t(n / 3 > baseLen ? (n / 3 < kMaxLen ? n / 3 : kMaxLen) : baseLen);

    // leaves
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
        }
        // length eases towards its target; hunger takes one LED at a time
        if (now - m.fedAt > kHungryMs && m.len > baseLen) { --m.len; m.fedAt = now; }
        const int32_t target = int32_t(m.len) * 256;
        const int32_t dl = int32_t(fx.dt) * 256 / 200;   // ~5 LEDs a second
        m.l8 = m.l8 < target ? (m.l8 + dl > target ? target : m.l8 + dl) : (m.l8 - dl / 4 < target ? target : m.l8 - dl / 4);
        const int32_t L = m.l8;
        const int32_t stride = L / 2 > 4 * 256 ? 4 * 256 : L / 2;
        int32_t gap = 0;        // how far the tail has caught up within this stride
        int32_t reach = 0;      // how far the head has gone
        uint8_t bunch = 0;
        if (m.state == CRAWL) {
            m.phase = uint16_t(m.phase + fx.dt);
            while (m.phase >= kStrideMs) { m.phase = uint16_t(m.phase - kStrideMs); m.tail += stride; }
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
            if (m.tail + L + stride >= L8) {   // reached the end: look around
                m.state = LOOK;
                m.t0 = now;
                m.phase = 0;
            }
        } else if (now - m.t0 > 1800) {
            // turn: the old head becomes the tail end of the reversed worm
            m.tail = L8 - (m.tail + L);
            if (m.tail < 0) m.tail = 0;
            m.dir ^= 1;
            m.state = CRAWL;
        }
        int32_t t8 = m.tail + gap, h8 = m.tail + L + reach;
        if (h8 > L8) h8 = L8;
        if (t8 > h8 - 256) t8 = h8 - 256;
        const int32_t a = m.dir ? L8 - h8 : t8, b = m.dir ? L8 - t8 : h8;   // strip coordinates

        // eat leaves under the head
        const int32_t head = m.dir ? a : b;
        for (uint8_t k = 0; k < leaves; ++k)
            if (lf[k].on && iabs(lf[k].x - (head - (m.dir ? -128 : 128))) < 256) {
                lf[k].on = 0;
                lf[k].back = now + uint32_t(fx.rng->range(3000, 9000));
                m.len = uint8_t(m.len + kGrow < maxLen ? m.len + kGrow : maxLen);
                m.fedAt = now;
                m.gulpAt = now ? now : 1;
            }

        // body: dim tail → striped body → bright head; a brighter hump while bunched
        const int32_t span = b - a;
        for (int32_t p = a >> 8; p <= (b - 1) >> 8 && p < int32_t(n); ++p) {
            if (p < 0) continue;
            const int32_t lo = a > p * 256 ? a : p * 256, hi = b < (p + 1) * 256 ? b : (p + 1) * 256;
            if (hi <= lo) continue;
            int32_t u = ((lo + hi) / 2 - a) * 255 / span;   // 0 at the left end
            if (!m.dir) u = 255 - u;                          // u: 0 at the head, 255 at the tail
            uint8_t v = uint8_t(255 - u * 3 / 4);
            v = m8::scale8(v, ((p + (m.tail >> 8)) & 1) ? 150 : 255);   // stripes
            const int32_t hump = 255 - iabs(u - 128) * 4;
            if (hump > 0) v = m8::qadd8(v, m8::scale8(uint8_t(hump), m8::scale8(bunch, 150)));
            if (m.gulpAt && now - m.gulpAt < kGulpMs) {   // swallowed berry travels down the body
                const int32_t g = int32_t((now - m.gulpAt) * 255 / kGulpMs);
                const int32_t d = 255 - iabs(u - g) * 6;
                if (d > 0) { fx.px[p] = fx.px[p].lerp(Rgb(255, 60, 0), uint8_t(d)); continue; }
            }
            if (u < 30) {
                v = 255;
                if (m.state == LOOK) v = uint8_t(120 + m8::scale8(m8::sin8(uint8_t(now / 3)), 135));
            }
            const Rgb c = fx.color(uint8_t(u)).scaled(v);
            fx.px[p] = fx.px[p].lerp(c, uint8_t(hi - lo >= 256 ? 255 : hi - lo));
        }
    }
}

// ---------------- Squishy Ball ----------------

namespace {
struct Ball {
    int32_t h, v;      // height of the bottom edge (Q8) and velocity (Q8 per second, + = up)
    uint32_t t0;
    uint8_t state, hue, ready;
};
enum BallState : uint8_t { AIR, SQUASH, WOBBLE };
constexpr uint8_t kMaxBalls = 4;
constexpr uint16_t kSquashMs = 80, kWobbleMs = 600;
}  // namespace

// Balls drop toward LED 0: stretched and trailing while fast, a bright flat splat on impact, then
// spring back up; now and then one wobbles at the top. Intensity = balls (1..4). Palette = ball colours.
void fxSquishyBall(Fx& fx) {
    Ball* bs = fx.alloc<Ball>(kMaxBalls);
    if (!bs) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    const uint16_t n = fx.n;
    const uint32_t now = fx.now;
    m8::fill(fx.px, n, Rgb());
    const int32_t top = int32_t(n) * 256 - 512 > 256 ? int32_t(n) * 256 - 512 : 256;
    // a fall from the top takes 1.2 s: h = g t² / 2 → g = 2 top / 1.44
    const int64_t g = int64_t(top) * 2 * 100 / 144;           // Q8 per s²
    const int32_t vTop = int32_t(int64_t(top) * 2 * 10 / 12);  // speed at the floor after a full fall
    uint8_t balls = uint8_t(1 + fx.intensity * 3u / 255u);
    if (n < 20) balls = 1;

    for (uint8_t i = 0; i < kMaxBalls; ++i) {
        Ball& b = bs[i];
        if (i >= balls) { b.ready = 0; continue; }
        if (!b.ready) {
            b.ready = 1;
            b.h = top - int32_t(fx.rnd(uint32_t(top / 3 + 1)));
            b.v = 0;
            b.hue = uint8_t(i * 64 + fx.rnd(40));
            b.state = AIR;
        }
        const uint32_t t = now - b.t0;
        if (b.state == AIR) {
            const int32_t before = b.v;
            b.v -= int32_t(g * fx.dt / 1000);
            b.h += int32_t(int64_t(b.v) * fx.dt / 1000);
            if (before > 0 && b.v <= 0 && fx.rng->chance(50)) { b.state = WOBBLE; b.t0 = now; b.v = 0; }
            if (b.h <= 0) { b.h = 0; b.state = SQUASH; b.t0 = now; }
        } else if (b.state == SQUASH) {
            if (t >= kSquashMs) {
                // springs back up, losing some energy; nearly flat → a fresh big bounce
                int32_t up = int32_t(int64_t(-b.v) * fx.rng->range(78, 92) / 100);
                if (up < vTop * 2 / 5) up = int32_t(int64_t(vTop) * fx.rng->range(85, 100) / 100);
                b.v = up;
                b.state = AIR;
                b.t0 = now;
            }
        } else if (t >= kWobbleMs) {
            b.state = AIR;
        }

        const Rgb c = fx.color(b.hue).maxBright();
        if (b.state == SQUASH) {
            const int32_t w = 6 * 256 - int32_t(t) * 3 * 256 / kSquashMs;
            Rgb splat = c;
            fun::span(fx, 0, w, splat.add(Rgb(60, 60, 60)), true);
            continue;
        }
        // stretch with speed: 2 LEDs at rest, up to 4 when fast; the trailing end dims
        int32_t sp = iabs(b.v);
        if (sp > vTop) sp = vTop;
        int32_t len = 2 * 256 + 2 * 256 * sp / (vTop ? vTop : 1);
        int32_t lo = b.h;
        if (b.state == WOBBLE) {
            const uint8_t ph = uint8_t(t * 255u * 3u / kWobbleMs);   // three wobbles
            len = 2 * 256 + (int32_t(m8::sin8(ph)) - 128) * 3;
            lo += (int32_t(m8::sin8(uint8_t(ph + 64))) - 128) * 2;
        }
        const bool falling = b.v < 0;
        const int32_t parts = 4;
        for (int32_t k = 0; k < parts; ++k) {
            const int32_t a = lo + len * k / parts, e = lo + len * (k + 1) / parts;
            // falling: bottom (leading) part brightest; rising: top part
            const int32_t lead = falling ? k : parts - 1 - k;   // 0 = the leading quarter
            const uint8_t dim = uint8_t(255 - lead * 60 * sp / (vTop ? vTop : 1));
            fun::span(fx, a, e, c.scaled(dim), true);
        }
    }
}
