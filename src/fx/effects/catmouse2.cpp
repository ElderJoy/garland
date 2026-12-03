// Cat & Mouse (redesign, 2026-12-03). A cartoon loop of 12-15 s on a black floor. Near the right end is a
// mouse hole: one black LED framed by two bright wood LEDs. On the left a cat sleeps: 4 dim LEDs in a palette
// colour that slowly breathe. A small yellow cheese lies in the middle.
//   1. A mouse (pink nose in front, 2 grey LEDs, a faint pink tail) leaves the hole and tiptoes to the cheese
//      in little hops, freezing now and then with a twitching nose.
//   2. It picks the cheese up (the yellow now rides in front of its nose) and starts back home.
//   3. The cat wakes: its green eye flashes twice, it crouches, then it springs and runs. The mouse freezes,
//      and bolts once the cat is close.
//   4. The chase: the cat is faster, the gap closes until it is two LEDs at the hole.
//   5. The mouse dives in; the cat hits the wall: the hole rims flash white, the cat squashes, springs back
//      and sits dazed with yellow stars flashing in front of its head.
//   6. It sits at the hole wagging its tail while the pink nose peeks out twice, then walks back and curls up.
//      The next mouse is already sneaking out behind it.
// Each round may differ: the mouse drops the cheese mid-run (it stays there for the next round), the cat
// catches the tail (a white squeak, the mouse escapes anyway), or two mice come out and one is a decoy that
// draws the cat while the other carries the cheese home.
// Speed = how fast everything moves. Effect = tension: how often the cat wakes early, before the mouse
// gets to the cheese.
#include "fx/fx.h"

using namespace m8;

namespace {

// ---- colours ----
constexpr Rgb kWood(90, 45, 10);
constexpr Rgb kCheese(255, 180, 0);
constexpr Rgb kMouse(150, 140, 150);
constexpr Rgb kNose(255, 70, 110);
constexpr Rgb kEye(120, 255, 0);
constexpr uint8_t kCheeseLvl = 102;        // the cheese at 40 %

// ---- timing, ms ----
constexpr uint32_t kHopEvery = 250, kHopMove = 150;
constexpr uint32_t kPick = 400, kTurn = 200;
constexpr uint32_t kWake = 700, kBump = 460, kDaze = 1000, kSit = 1600, kCatTurn = 250, kCurl = 600;
constexpr uint32_t kNap = 700;             // the cat sleeps at least this long

enum : uint8_t { mIn, mQueued, mHop, mFreeze, mPick, mHold, mRun };
enum : uint8_t { cSleep, cWake, cRun, cBump, cDaze, cSit, cTurn, cWalk, cCurl };

struct Mouse {
    int32_t m;               // nose front edge, 1/256 LED
    int32_t from, to, goal;  // current hop and where the hops lead
    int32_t v;               // run speed, 1/256 LED per second
    uint32_t t0, dur, turnT;
    uint8_t mode, hops;      // hops until the next freeze
    int8_t f;                // facing: +1 right (home), -1 left
    bool carry;
};

struct Cat {
    int32_t front;           // front edge of the eye, 1/256 LED
    int32_t v;
    uint32_t t0, stumble;
    uint8_t mode, chased;
    int8_t f;
    bool caught;
};

struct State {
    Mouse mice[2];
    Cat cat;
    int32_t cheese;          // left edge on the floor, 1/256 LED; -1 = none (carried or eaten)
    uint32_t cheeseT;        // when it appeared (fades in)
    int32_t D0, dropAt;      // chase: run length, remaining distance when the cheese falls (0 = never)
    uint32_t pickT, wakeDelay, squeakT, bumpT;
    int32_t squeakX;
    uint8_t earlyAt;         // % of the way to the cheese when the cat wakes early; 0 = not early
    bool decoy, catchPlan, launched;
};

struct Geo {                 // layout, from the strip length
    int32_t hole;            // LED index of the hole
    int32_t sleep;           // front edge of the sleeping cat (facing left), 1/256 LED
    int32_t k;               // scale, 256 = a 144-LED strip
    int32_t gap0;            // the cat is this close when the mouse bolts, 1/256 LED
    int32_t vm;              // mouse run speed, 1/256 LED per second
    int32_t hop;             // one tiptoe hop, 1/256 LED
};

int32_t lerpQ(int32_t a, int32_t b, uint8_t u) { return a + int32_t(int64_t(b - a) * u / 255); }
uint8_t frac(uint32_t e, uint32_t dur) { return e >= dur ? 255 : uint8_t(e * 255u / dur); }
uint8_t easeOut(uint8_t u) { return uint8_t(255 - (255 - u) * (255 - u) / 255); }

// span [a, b) in strip coordinates, anti-aliased, covering what is below at opacity alpha;
// clip = nothing at or right of it (inside the hole)
void paint(Fx& fx, int32_t a, int32_t b, Rgb c, uint8_t alpha, int32_t clip) {
    if (b > clip) b = clip;
    if (b <= a) return;
    int32_t i0 = a >> 8, i1 = (b - 1) >> 8;
    if (i0 < 0) i0 = 0;
    if (i1 > int32_t(fx.n) - 1) i1 = int32_t(fx.n) - 1;
    for (int32_t i = i0; i <= i1; ++i) {
        const int32_t lo = a > i * 256 ? a : i * 256, hi = b < (i + 1) * 256 ? b : (i + 1) * 256;
        if (hi <= lo) continue;
        const uint8_t w = hi - lo >= 256 ? 255 : uint8_t(hi - lo);
        fx.px[i] = fx.px[i].lerp(c, scale8(w, alpha));
    }
}

// a piece of a body from a to b behind its front edge (a < b), facing f
void piece(Fx& fx, int32_t front, int8_t f, int32_t a, int32_t b, Rgb c, uint8_t alpha, int32_t clip) {
    if (f > 0) paint(fx, front - b, front - a, c, alpha, clip);
    else paint(fx, front + a, front + b, c, alpha, clip);
}

// Cat body colour: the most saturated palette colour that is not close to the green eye or the cheese.
Rgb catColor(const Fx& fx) {
    Rgb best(255, 110, 0);
    int bestScore = -1;
    for (uint8_t i = 0; i < fx.pal->cleanCount(); ++i) {
        const Rgb c = fx.pal->clean(i).maxBright();
        const uint8_t hi = c.r > c.g ? (c.r > c.b ? c.r : c.b) : (c.g > c.b ? c.g : c.b);
        const uint8_t lo = c.r < c.g ? (c.r < c.b ? c.r : c.b) : (c.g < c.b ? c.g : c.b);
        int d = c.dist(kEye);
        if (c.dist(kCheese) < d) d = c.dist(kCheese);
        if (c.dist(kNose) < d) d = c.dist(kNose);
        const int score = (hi - lo) * 2 + (d > 300 ? 300 : d);
        if (score > bestScore) { bestScore = score; best = c; }
    }
    return best.scaled(190);                 // a bit dimmer than the eye, like the cars' bodies
}

// eye (1 LED), body, 2-LED tail whose two halves sway in brightness
void drawCat(Fx& fx, int32_t front, int8_t f, uint8_t eye, int32_t body, int32_t tail, Rgb bodyC, uint8_t sway,
             uint8_t swing, uint8_t alpha) {
    piece(fx, front, f, 0, 256, kEye.scaled(eye), alpha, INT32_MAX);
    piece(fx, front, f, 256, 256 + body, bodyC, alpha, INT32_MAX);
    if (tail <= 0) return;
    const uint8_t base = 64;                 // ~25 % of the body
    const uint8_t near = uint8_t(base * (255 - swing + scale8(sway, swing)) / 255);
    const uint8_t tip = uint8_t(base * (255 - scale8(sway, swing)) / 255);
    piece(fx, front, f, 256 + body, 256 + body + tail / 2, bodyC.scaled(near), alpha, INT32_MAX);
    piece(fx, front, f, 256 + body + tail / 2, 256 + body + tail, bodyC.scaled(tip), alpha, INT32_MAX);
}

// nose, 2 grey LEDs, faint pink tail; the carried cheese rides in front of the nose
void drawMouse(Fx& fx, int32_t m, int8_t f, uint8_t nose, uint8_t alpha, bool carry, int32_t clip) {
    if (carry) piece(fx, m, int8_t(-f), 0, 512, kCheese.scaled(kCheeseLvl), alpha, clip);
    piece(fx, m, f, 0, 256, kNose.scaled(nose), alpha, clip);
    piece(fx, m, f, 256, 768, kMouse, alpha, clip);
    piece(fx, m, f, 768, 1024, kNose.scaled(55), alpha, clip);
}

int32_t cheeseSpot(Fx& fx) { return int32_t(fx.n) * fx.rng->range(50, 59) / 100 * 256; }

// tail end of a mouse (the edge the cat runs at)
int32_t backOf(const Mouse& ms) { return ms.f > 0 ? ms.m - 1024 : ms.m; }

void turnMouse(Mouse& ms, int8_t f, uint32_t now) {
    if (ms.f == f) return;
    ms.m -= ms.f * 1024;                     // same place, nose on the other side
    ms.f = f;
    ms.turnT = now;
}

void startHop(Mouse& ms, const Geo& g, uint32_t now) {
    ms.mode = mHop;
    ms.from = ms.m;
    const int32_t d = ms.goal - ms.m;
    ms.to = d > g.hop ? ms.m + g.hop : d < -g.hop ? ms.m - g.hop : ms.goal;
    ms.t0 = now;
}

void launchMouse(Fx& fx, State& st, Mouse& ms, const Geo& g, bool decoy, uint32_t at) {
    ms.mode = mQueued;
    ms.t0 = at;
    ms.f = -1;
    ms.m = g.hole * 256;                     // fully inside, nose at the hole
    ms.carry = false;
    ms.turnT = 0;
    ms.hops = uint8_t(fx.rng->range(5, 10));
    int32_t goal = st.cheese + 512;          // nose touching the cheese
    if (decoy) goal = st.cheese - (6 * g.k > 4 * 256 ? 6 * g.k : 4 * 256);
    ms.goal = goal;
}

void newRound(Fx& fx, State& st, const Geo& g, uint32_t now) {
    if (st.cheese < 0) { st.cheese = cheeseSpot(fx); st.cheeseT = now; }
    st.decoy = fx.rng->u8() < 26;                                      // 10 %
    st.catchPlan = fx.rng->u8() < 38;                                  // 15 %
    st.dropAt = fx.rng->u8() < 51 ? 1 : 0;                             // 20 %, set properly at the bolt
    st.earlyAt = fx.rng->u8() < uint8_t(fx.intensity * 200u / 255u) ? uint8_t(fx.rng->range(25, 80)) : 0;
    st.wakeDelay = uint32_t(fx.rng->range(150, 500));
    st.launched = true;
    st.cat.caught = false;
    launchMouse(fx, st, st.mice[0], g, false, now + 200);
    if (st.decoy) launchMouse(fx, st, st.mice[1], g, true, now + 650);
    else st.mice[1].mode = mIn;
}

bool isOut(const Mouse& ms) { return ms.mode != mIn && ms.mode != mQueued; }

void wakeCat(State& st, uint32_t now) {
    Cat& c = st.cat;
    c.front -= c.f * (4 * 256 + 512);        // the curled-up body stays put; the eye comes up on its right
    c.f = 1;
    c.mode = cWake;
    c.t0 = now;
    c.v = 0;
    c.caught = false;
    c.stumble = 0;
    uint8_t chased = 0;
    int32_t best = INT32_MAX;
    for (uint8_t i = 0; i < 2; ++i)
        if (isOut(st.mice[i]) && backOf(st.mice[i]) < best) { best = backOf(st.mice[i]); chased = i; }
    c.chased = chased;
    for (uint8_t i = 0; i < 2; ++i) {
        Mouse& ms = st.mice[i];
        if (ms.mode == mQueued) { ms.mode = mIn; continue; }
        if (!isOut(ms)) continue;
        if (ms.mode == mPick) { ms.carry = true; st.cheese = -1; }
        ms.mode = mHold;                     // freeze; the chased one bolts when the cat is close
        ms.t0 = now;
        if (i != chased) { turnMouse(ms, 1, now); ms.mode = mRun; ms.v = 0; }
    }
}

void bolt(Fx& fx, State& st, Mouse& ms, const Geo& g, uint32_t now, bool chased) {
    turnMouse(ms, 1, now);
    ms.mode = mRun;
    ms.v = g.vm;
    if (!chased) return;
    st.D0 = g.hole * 256 - ms.m;
    if (st.dropAt && ms.carry) st.dropAt = st.D0 * fx.rng->range(35, 66) / 100;
    else st.dropAt = 0;
}

void stepMouse(Fx& fx, State& st, uint8_t i, const Geo& g, uint32_t now) {
    Mouse& ms = st.mice[i];
    const uint32_t e = now - ms.t0;
    switch (ms.mode) {
    case mQueued:
        if (int32_t(now - ms.t0) >= 0) startHop(ms, g, now);
        break;
    case mHop:
        ms.m = lerpQ(ms.from, ms.to, ease8InOutCubic(frac(e, kHopMove)));
        if (e < kHopEvery) break;
        ms.m = ms.to;
        if (ms.m == ms.goal) {
            if (ms.carry) { ms.mode = mIn; break; }                       // home with the cheese
            if (i == 0 && st.cheese >= 0) {                                // pick it up and turn home
                ms.mode = mPick;
                ms.t0 = now;
                turnMouse(ms, 1, now);
            } else {
                ms.mode = mHold;                                           // the decoy waits, nose twitching
                ms.t0 = now;
            }
        } else if (--ms.hops == 0) {
            ms.hops = uint8_t(fx.rng->range(5, 10));
            ms.mode = mFreeze;
            ms.t0 = now;
            ms.dur = uint32_t(fx.rng->range(500, 1001));
        } else {
            startHop(ms, g, now);
        }
        break;
    case mFreeze:
        if (e >= ms.dur) startHop(ms, g, now);
        break;
    case mPick:
        if (e >= kPick) {
            ms.carry = true;
            st.cheese = -1;
            st.pickT = now;
            ms.goal = (g.hole + 4) * 256 + 64;                             // tail past the hole
            startHop(ms, g, now);
        }
        break;
    case mHold:
        if (st.cat.mode == cRun && st.cat.chased == i && backOf(ms) - st.cat.front <= g.gap0) bolt(fx, st, ms, g, now, true);
        break;
    case mRun: {
        if (ms.v < g.vm && !(st.cat.chased == i && st.cat.caught)) ms.v = g.vm;
        const int32_t wob = int32_t(sin8(uint8_t(now / 4 + i * 90))) - 128;   // a little scurry
        ms.m += int32_t(int64_t(ms.v + ms.v * wob / 1280) * fx.dt / 1000);
        const int32_t left = g.hole * 256 - ms.m;
        if (ms.carry && st.dropAt > 0 && st.cat.chased == i && left <= st.dropAt) {
            if (left >= int32_t(fx.n) * 256 / 4) { ms.carry = false; st.cheese = ms.m; st.cheeseT = now - 800; }
            st.dropAt = 0;
        }
        if (ms.m - 1024 >= g.hole * 256) {
            ms.mode = mIn;
            if (ms.carry) ms.carry = false;                                // cheese delivered
        }
        break;
    }
    default:
        break;
    }
}

void stepCat(Fx& fx, State& st, const Geo& g, uint32_t now) {
    Cat& c = st.cat;
    const uint32_t e = now - c.t0;
    Mouse& ms = st.mice[c.chased];
    switch (c.mode) {
    case cSleep: {
        if (e < kNap || !st.launched) break;
        const Mouse& a = st.mice[0];
        bool wake = false;
        if (st.earlyAt && !a.carry && (a.mode == mHop || a.mode == mFreeze)) {
            const int32_t all = g.hole * 256 - a.goal, done = g.hole * 256 - a.m;
            wake = all > 0 && done * 100 >= all * st.earlyAt;
        }
        if (a.carry && isOut(a) && now - st.pickT >= st.wakeDelay && (!st.decoy || !isOut(st.mice[1]) || st.mice[1].mode == mHold))
            wake = true;
        if (st.decoy && a.mode == mIn && st.mice[1].mode == mHold) wake = true;   // the cheese got home first
        if (wake) { wakeCat(st, now); break; }
        if (!isOut(st.mice[0]) && !isOut(st.mice[1]) && st.mice[0].mode != mQueued && st.mice[1].mode != mQueued
            && e > 1500) newRound(fx, st, g, now);                         // nobody out: send the next mouse
        break;
    }
    case cWake:
        if (e >= kWake) { c.mode = cRun; c.t0 = now; }
        break;
    case cRun: {
        int32_t vt = g.vm * 14 / 10;                                       // sprint at the frozen mouse
        if (ms.mode == mRun) {
            const int32_t left = g.hole * 256 - ms.m, gap = backOf(ms) - c.front;
            if (int32_t(now - c.stumble) < 0) vt = g.vm / 2;
            else if (st.catchPlan && !c.caught) {                          // aim to reach the tail at 60 % of the run
                const int32_t den = left - st.D0 * 4 / 10;
                vt = den > 256 ? int32_t(int64_t(ms.v) * (den + gap) / den) : g.vm * 24 / 10;
            } else if (left > 256) {                                       // the gap closes to 2 LEDs at the hole
                vt = int32_t(int64_t(ms.v) * (left + gap - 512) / left);
            } else vt = c.v;
            if (st.catchPlan && !c.caught && gap <= 64) {                  // got the tail: squeak, the mouse escapes
                c.caught = true;
                st.squeakT = now;
                st.squeakX = backOf(ms) + 128;
                ms.v = g.vm * 3 / 2;
                c.stumble = now + 250;
                c.v = g.vm / 2;
            }
        } else if (ms.mode == mIn) vt = c.v > g.vm ? c.v : g.vm;
        if (vt < g.vm * 8 / 10) vt = g.vm * 8 / 10;
        if (vt > g.vm * 24 / 10) vt = g.vm * 24 / 10;
        const int32_t acc = g.vm * 5 * int32_t(fx.dt) / 1000 + 1;
        c.v = c.v < vt ? (c.v + acc < vt ? c.v + acc : vt) : (c.v - acc > vt ? c.v - acc : vt);
        c.front += int32_t(int64_t(c.v) * fx.dt / 1000);
        if (isOut(ms) && c.front > backOf(ms) + 64) c.front = backOf(ms) + 64;
        if (c.front >= (g.hole - 1) * 256) {                               // the wall
            c.front = (g.hole - 1) * 256;
            c.mode = cBump;
            c.t0 = now;
            st.bumpT = now;
        }
        break;
    }
    case cBump:
        if (e >= 160) c.front = (g.hole - 1) * 256 - 3 * easeOut(frac(e - 160, kBump - 160)) * 256 / 255;
        if (e >= kBump) { c.front = (g.hole - 4) * 256; c.mode = cDaze; c.t0 = now; }
        break;
    case cDaze:
        if (e >= kDaze) { c.mode = cSit; c.t0 = now; }
        break;
    case cSit:
        if (e >= kSit) {
            c.mode = cTurn;
            c.t0 = now;
            if (st.cheese < 0) { st.cheese = cheeseSpot(fx); st.cheeseT = now; }   // a new cheese turns up
        }
        break;
    case cTurn:
        if (e >= kCatTurn) {
            c.front -= c.f * 7 * 256;
            c.f = -1;
            c.mode = cWalk;
            c.t0 = now;
            st.launched = false;
        }
        break;
    case cWalk:
        c.front -= int32_t(int64_t(g.vm) * 11 / 10 * fx.dt / 1000);
        if (!st.launched && c.front <= (g.hole - int32_t(fx.n) / 5) * 256) newRound(fx, st, g, now);   // the next mouse sneaks out
        if (c.front <= g.sleep) { c.front = g.sleep; c.mode = cCurl; c.t0 = now; }
        break;
    case cCurl:
        if (e >= kCurl) { c.mode = cSleep; c.t0 = now; }
        break;
    default:
        break;
    }
}

}  // namespace

void fxCatMouse2(Fx& fx) {
    for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = Rgb(0, 0, 0);
    State* st = fx.alloc<State>();
    if (fx.n < 40 || !st) {                                                // too short for the story: a mouse and a cat going to and fro
        const uint16_t x = uint16_t(triwave8(uint8_t(fx.now / 16)) * uint32_t(fx.n - 1) / 255);
        fx.px[x] = kNose;
        if (fx.n > 4) fx.px[x >= 3 ? x - 3 : x + 3] = catColor(fx);
        return;
    }
    const uint32_t now = fx.now;
    Geo g;
    g.hole = int32_t(fx.n) * 85 / 100;
    g.sleep = int32_t(fx.n) * 18 / 100 * 256;
    g.k = int32_t(fx.n) * 256 / 144;
    g.gap0 = 20 * g.k > 6 * 256 ? 20 * g.k : 6 * 256;
    g.vm = 25 * g.k;
    g.hop = 2 * g.k > 256 ? 2 * g.k : 256;

    if (fx.call == 0) {
        st->cat.front = g.sleep;
        st->cat.f = -1;
        st->cat.mode = cSleep;
        st->cat.t0 = now - kNap;
        st->cheese = -1;
        st->squeakT = st->bumpT = now - 10000;
        newRound(fx, *st, g, now + 200);
        st->cheeseT = now - 800;
    }

    for (uint8_t i = 0; i < 2; ++i) stepMouse(fx, *st, i, g, now);
    stepCat(fx, *st, g, now);
    Cat& c = st->cat;
    fx.busy = c.mode != cSleep && c.mode != cWalk && c.mode != cCurl;

    // ---- the set: cheese on the floor, the hole ----
    const int32_t clip = g.hole * 256;
    if (st->cheese >= 0) {
        const uint8_t in = frac(now - st->cheeseT, 800);
        paint(fx, st->cheese, st->cheese + 512, kCheese.scaled(kCheeseLvl), in, INT32_MAX);
    }
    const uint32_t eb = now - st->bumpT;
    const uint8_t flash = eb < 60 ? 230 : eb < 160 ? uint8_t(230 * (160 - eb) / 100) : 0;
    const Rgb rim = kWood.lerp(Rgb(255, 255, 255), flash);
    fx.px[g.hole - 1] = rim;
    fx.px[g.hole + 1] = rim;
    if (c.mode == cSit) {                                                  // the nose peeks out twice
        const uint32_t e = now - c.t0;
        for (uint8_t p = 0; p < 2; ++p) {
            const uint32_t a = 300 + p * 650;
            if (e >= a && e < a + 350) fx.px[g.hole] = kNose.scaled(uint8_t(sin8(uint8_t((e - a) * 128 / 350)) * 200 / 255));
        }
    }

    // ---- mice ----
    for (uint8_t i = 0; i < 2; ++i) {
        const Mouse& ms = st->mice[i];
        if (ms.mode == mPick) {                                            // the cheese slides up to the front of the nose
            const uint8_t u = ease8InOutCubic(frac(now - ms.t0, kPick - 50));
            const int32_t x = lerpQ(st->cheese, ms.m, u);
            paint(fx, x, x + 512, kCheese.scaled(kCheeseLvl), 255, INT32_MAX);
        }
        if (!isOut(ms)) continue;
        const bool still = ms.mode == mFreeze || ms.mode == mHold;
        const uint8_t nose = still ? ((now / 70) & 1 ? 255 : 140) : 255;   // a frozen mouse twitches its nose
        const uint32_t et = now - ms.turnT;
        if (ms.turnT && et < kTurn) {                                      // turning: one way fades into the other
            const uint8_t u = frac(et, kTurn);
            drawMouse(fx, ms.m - ms.f * 1024, int8_t(-ms.f), nose, uint8_t(255 - u), false, clip);
            drawMouse(fx, ms.m, ms.f, nose, u, ms.carry, clip);
        } else {
            drawMouse(fx, ms.m, ms.f, nose, 255, ms.carry, clip);
        }
    }

    // ---- cat ----
    const Rgb body = catColor(fx);
    const uint32_t e = now - c.t0;
    uint8_t eye = 220, swing = 110;
    int32_t blen = 4 * 256, tlen = 512;
    Rgb bc = body;
    uint8_t sway = sin8(uint8_t(now * 256 / 1000));                       // the tail sways at 1 Hz
    switch (c.mode) {
    case cSleep: {
        const uint8_t breath = sin8(uint8_t(now * 256 / 3000));
        bc = body.scaled(uint8_t(45 + scale8(breath, 70)));
        eye = 0;
        tlen = 0;
        break;
    }
    case cCurl: {
        const uint8_t u = frac(e, kCurl);
        const uint8_t breath = sin8(uint8_t(now * 256 / 3000));
        bc = body.lerp(body.scaled(uint8_t(45 + scale8(breath, 70))), u);
        eye = uint8_t(220 - scale8(u, 220));
        tlen = 512 - 512 * u / 255;
        break;
    }
    case cWake:
        eye = e < 300 ? ((e / 75) % 2 == 0 ? 255 : 30) : 230;            // two green flashes
        bc = body.scaled(uint8_t(115 + scale8(frac(e, 200), 140)));
        tlen = 512 * frac(e, 300) / 255;
        if (e >= 300) {                                                    // crouch: 1 LED shorter for 400 ms
            const uint8_t in = frac(e - 300, 60), out = e < 640 ? 255 : uint8_t(255 - frac(e - 640, 60));
            blen = 4 * 256 - 256 * (in < out ? in : out) / 255;
        }
        break;
    case cBump: {
        const uint8_t sq = e < 60 ? frac(e, 60) : e < 160 ? 255 : uint8_t(255 - frac(e - 160, 200));   // squash to 4 LEDs and back
        blen = 4 * 256 - 1024 * sq / 255 / 2;
        tlen = 512 - 256 * sq / 255;
        eye = 255;
        break;
    }
    case cDaze:
        eye = uint8_t(90 + scale8(sin8(uint8_t(now / 3)), 80));            // groggy
        break;
    case cSit:
        sway = sin8(uint8_t(now * 512 / 1000));                            // wags harder
        swing = 200;
        for (uint8_t p = 0; p < 2; ++p) if (e >= 300 + p * 650u && e < 650 + p * 650u) eye = 255;   // stares at the nose
        break;
    case cWalk:
        bc = body.scaled(uint8_t(225 + scale8(sin8(uint8_t(now * 256 / 250)), 30)));   // a trotting bob
        break;
    default:
        break;
    }
    if (c.mode == cTurn) {                                                 // turning around in place
        const uint8_t u = frac(e, kCatTurn);
        drawCat(fx, c.front, c.f, eye, blen, tlen, bc, sway, swing, uint8_t(255 - u));
        drawCat(fx, c.front - c.f * 7 * 256, int8_t(-c.f), eye, blen, tlen, bc, sway, swing, u);
    } else {
        drawCat(fx, c.front, c.f, eye, blen, tlen, bc, sway, swing, 255);
    }

    // ---- sparks: dazed stars, the squeak ----
    if (c.mode == cDaze) {
        const uint8_t fade = e > kDaze - 200 ? uint8_t((kDaze - e) * 255 / 200) : 255;
        const int32_t at = c.front >> 8;                                   // the free LEDs between head and wall
        for (uint8_t j = 0; j < 3; ++j) {
            const int32_t x = at + j;
            if (x < 0 || x >= g.hole - 1) continue;
            const uint8_t ph = uint8_t((e + j * 120) % 360 * 255 / 360);
            fx.px[x].add(Rgb(255, 210, 30).scaled(scale8(triwave8(ph) > 150 ? uint8_t((triwave8(ph) - 150) * 255 / 105) : 0, fade)));
        }
    }
    const uint32_t es = now - st->squeakT;
    if (es < 300) {
        const int32_t x = st->squeakX >> 8;
        if (x >= 0 && x < fx.n) fx.px[x] = fx.px[x].lerp(Rgb(255, 255, 255), uint8_t(255 - es * 255 / 300));
    }
}
