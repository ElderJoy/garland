// Tennis (idea: chat 2026-12-01). Two white 2-LED rackets, one at each end, and a bright yellow ball on a
// black court. A racket hits the ball with a sharp short move; the ball flies fast to the other end and slows
// down a little. On the way it bounces 3-4 times, each bounce a bit lower and shorter: it flashes almost
// white when it touches the ground and is a slightly darker yellow at the top of a bounce. Every hit is a
// bit different (force, so speed and bounces). Between hits the rackets drift slowly in a small zone near
// their end. Every 5-10 hits a racket misses and the ball flies out at its end; then the player who scored
// serves: the ball bounces twice in place in front of the racket, and the racket hits it. A dim net sits in
// the middle. Each racket has its own palette colour. Now and then a racket smashes: a very fast flat shot
// with no bounces. A really fast ball leaves a short faint trail (up to 6 LEDs); a slow one none. Some missed points
// end in the net instead: the ball stops at the net, drops with two small bounces, the net flashes, and the
// other player serves.
// Speed = how fast everything moves. Effect = power (how fast the shots are).
#include "fx/fx.h"

using namespace m8;

namespace {

enum : uint8_t { kPause, kServe, kFlight, kNet };
constexpr uint32_t kNetDrop = 700;           // ms, the ball drops at the net
constexpr uint32_t kLunge = 130;            // ms, a sharp racket move
constexpr uint32_t kServeBounce = 450;      // ms, one bounce in place while serving

struct Move {                // racket front LED position over time, 1/256 LED from its own end
    int32_t from, to;
    uint32_t t0, dur;
    bool sharp;
};

struct State {
    Move pad[2];
    uint32_t t0, T, Ta;      // flight start, flight length, when the receiver meets the ball (ms)
    int32_t x0, x1;          // ball flight, 1/256 LED (strip coordinates)
    int32_t aimD;            // where the receiver meets the ball, 1/256 LED from its end
    uint8_t phase, side;     // side = who hit last / who serves
    uint8_t arcs, amp, slow; // bounces in this flight, height of the first (/255), slow-down (/256)
    uint8_t hits, rally;     // hits so far, hits until a miss
    bool goal, lunged, smash, net;
};

int32_t padAt(const Move& m, uint32_t now) {
    const uint32_t e = now - m.t0;
    if (int32_t(e) <= 0) return m.from;
    if (e >= m.dur) return m.to;
    const uint8_t u = uint8_t(e * 255u / m.dur);
    const uint8_t k = m.sharp ? uint8_t(255 - (255 - u) * (255 - u) / 255) : ease8InOutCubic(u);
    return m.from + (m.to - m.from) * k / 255;
}

void moveTo(Move& m, uint32_t now, int32_t to, uint32_t dur, bool sharp) {
    m.from = padAt(m, now);
    m.to = to;
    m.t0 = now;
    m.dur = dur ? dur : 1;
    m.sharp = sharp;
}

// a slow move: about 3 LEDs per second, at least 400 ms, at most maxDur
void drift(Move& m, uint32_t now, int32_t to, uint32_t maxDur) {
    const int32_t d = to - padAt(m, now);
    uint32_t dur = uint32_t(d < 0 ? -d : d) * 1000u / (3 * 256);
    if (dur < 400) dur = 400;
    if (dur > maxDur) dur = maxDur;
    moveTo(m, now, to, dur, false);
}

int32_t dirOf(uint8_t side) { return side == 0 ? 1 : -1; }
// distance from a side's end (1/256 LED) -> strip position
int32_t place(const Fx& fx, uint8_t side, int32_t d) { return side == 0 ? d : (int32_t(fx.n) - 1) * 256 - d; }
int32_t zone(Fx& fx) { return fx.rng->range(2 * 256, 7 * 256); }   // racket front, 2..7 LEDs from the end

// the side that hits launches the ball from x0 towards the other side
void launch(Fx& fx, State& st, uint8_t side, int32_t x0, uint32_t now, bool serve) {
    const uint8_t r = uint8_t(1 - side);
    const uint32_t base = (2300u - fx.intensity * 1200u / 255u) * fx.n / 144u;
    st.side = side;
    st.x0 = x0;
    st.goal = ++st.hits >= st.rally;
    st.aimD = zone(fx);
    const int32_t meet = place(fx, r, st.aimD) + dirOf(r) * 256;
    st.Ta = base * 100u / uint32_t(fx.rng->range(85, 116));      // force: ±15 %
    st.smash = !serve && fx.rng->u8() < 40;                        // about one shot in six
    if (st.smash) st.Ta = st.Ta * 11 / 20;
    st.x1 = st.goal ? (r == 0 ? -3 * 256 : (int32_t(fx.n) + 2) * 256) : meet;
    st.net = st.goal && fx.rng->u8() < 100;                        // about 4 missed points in 10 end in the net
    if (st.net) st.x1 = int32_t(fx.n / 2) * 256 - dirOf(r) * 192;
    st.T = st.Ta;
    if (st.goal && meet != x0) {                                   // a bit further, a bit longer
        const int64_t a = st.x1 - x0, b = meet - x0;
        st.T = uint32_t(int64_t(st.Ta) * (a < 0 ? -a : a) / (b < 0 ? -b : b));
    }
    st.arcs = uint8_t(fx.rng->range(3, 5));
    st.amp = uint8_t(fx.rng->range(230, 256));
    st.slow = uint8_t(fx.rng->range(77, 128));                    // ends at 50-70 % of its start speed
    st.lunged = false;
    st.t0 = now;
    st.phase = kFlight;
    int32_t pre = st.aimD + fx.rng->range(1, 3) * 256 * (fx.rng->u8() & 1 ? 1 : -1);   // waits a bit off
    if (pre < 2 * 256) pre = 2 * 256;
    if (pre > 7 * 256) pre = 7 * 256;
    drift(st.pad[r], now, pre, st.Ta > 400 ? st.Ta - 250 : 150);
    drift(st.pad[side], now, zone(fx), 1600);                     // the hitter drifts back
}

// ball height (0..255) over a flight at u (0..255): bounces, each one lower and shorter; a smash flies flat
uint8_t flightHeight(const State& st, uint8_t u) {
    if (st.smash) return 140;
    static const uint16_t kLen[4] = {256, 205, 164, 131};
    static const uint16_t kAmp[4] = {256, 236, 216, 196};
    uint32_t total = 0;
    for (uint8_t k = 0; k < st.arcs; ++k) total += kLen[k];
    uint32_t at = uint32_t(u) * total / 256;
    uint8_t k = 0;
    while (k + 1 < st.arcs && at >= kLen[k]) at -= kLen[k++];
    const uint32_t p = at * 255 / kLen[k];                         // 0..255 within the bounce
    return uint8_t(4 * p * (255 - p) / 255 * st.amp / 255 * kAmp[k] / 256);
}

// yellow, very dark high up, flashing almost white at the ground
Rgb ballColor(uint8_t h) {
    Rgb c = Rgb(255, 200, 0).scaled(uint8_t(255 - h * 228 / 255));
    const uint32_t g = (255u - h) * (255u - h) / 255u;
    return c.lerp(Rgb(255, 255, 210), uint8_t(g * g / 255u * 250u / 255u));
}

// ball position over a flight, e ms after the hit
int32_t ballAt(const State& st, uint32_t e) {
    const uint32_t u = e >= st.T ? 256 : e * 256 / st.T;
    const int64_t num = int64_t(u) * 256 - int64_t(st.slow) * u * u / 512;
    const int64_t den = 65536 - int64_t(st.slow) * 128;
    return st.x0 + int32_t((st.x1 - st.x0) * num / den);
}

// a dot between LEDs, added on top (anti-aliased, a bit boosted)
void dot(Fx& fx, int32_t x, const Rgb& c, bool over) {
    if (x <= -256 || x >= int32_t(fx.n) * 256) return;
    const int32_t i = x >> 8;
    const uint8_t w = uint8_t(x & 255);
    const uint32_t wa = (255u - w) * 3 / 2, wb = uint32_t(w) * 3 / 2;
    const uint8_t a = uint8_t(wa > 255 ? 255 : wa), b = uint8_t(wb > 255 ? 255 : wb);
    if (i >= 0 && i < fx.n) { if (over) fx.px[i] = fx.px[i].lerp(c, a); else fx.px[i].add(c.scaled(a)); }
    if (i + 1 < fx.n) { if (over) fx.px[i + 1] = fx.px[i + 1].lerp(c, b); else fx.px[i + 1].add(c.scaled(b)); }
}

// anti-aliased box from a (1/256 LED), len LEDs long
void box(Fx& fx, int32_t a, int32_t len, const Rgb& c) {
    const int32_t b = a + len * 256;
    for (int32_t i = (a >> 8) - 1; i <= (b >> 8) + 1; ++i) {
        if (i < 0 || i >= fx.n) continue;
        const int32_t lo = i * 256 > a ? i * 256 : a, hi = (i + 1) * 256 < b ? (i + 1) * 256 : b;
        if (hi > lo) fx.px[i].add(c.scaled(uint8_t((hi - lo) >= 256 ? 255 : hi - lo)));
    }
}

}  // namespace

void fxTennis(Fx& fx) {
    for (uint16_t i = 0; i < fx.n; ++i) fx.px[i] = Rgb(0, 0, 0);
    State* st = fx.alloc<State>();
    if (!st) return;
    if (fx.n < 24) {                                               // too short for a court: just a ball going to and fro
        const uint32_t x = triwave8(uint8_t(fx.now / 8)) * uint32_t(fx.n - 1) / 255;
        fx.px[x] = Rgb(255, 200, 0);
        return;
    }
    const uint32_t now = fx.now;
    if (fx.call == 0) {
        for (uint8_t s = 0; s < 2; ++s) { st->pad[s] = {4 * 256, 4 * 256, now, 1, false}; }
        st->phase = kPause;
        st->t0 = now;
        st->T = 600;
        st->side = fx.rng->u8() & 1;
        st->hits = 0;
        st->rally = uint8_t(fx.rng->range(5, 11));
    }
    int32_t ball = 0;
    uint8_t height = 0;
    bool showBall = false;
    const uint32_t e = now - st->t0;

    if (st->phase == kPause) {
        if (e >= st->T) {                                          // serve: ball in front of the server
            st->phase = kServe;
            st->t0 = now;
            drift(st->pad[st->side], now, 3 * 256, kServeBounce);  // draws back a little
        }
    } else if (st->phase == kServe) {
        const uint32_t serveLen = 2 * kServeBounce;
        ball = place(fx, st->side, 6 * 256);
        const uint32_t q = e * 256 / kServeBounce + 128;          // starts high, two bounces, high again
        const uint32_t p = q & 255;
        height = uint8_t(4 * p * (255 - p) / 255);
        showBall = true;
        if (!st->lunged && e + kLunge >= serveLen) {
            st->lunged = true;
            moveTo(st->pad[st->side], now, 5 * 256, kLunge, true);
        }
        if (e >= serveLen) {
            st->hits = 0;
            launch(fx, *st, st->side, ball, now, true);
        }
    } else if (st->phase == kFlight) {
        const uint8_t r = uint8_t(1 - st->side);
        if (!st->lunged && !st->net && e + kLunge >= st->Ta) {
            st->lunged = true;
            if (st->goal) moveTo(st->pad[r], now + kLunge + 60, st->aimD + 2 * 256, kLunge, true);   // too late, wrong place
            else moveTo(st->pad[r], now, st->aimD, kLunge, true);
        }
        const uint32_t u = e >= st->T ? 256 : e * 256 / st->T;
        ball = ballAt(*st, e);
        height = flightHeight(*st, uint8_t(u > 255 ? 255 : u));
        showBall = true;
        if (e >= st->T) {
            if (st->net) {                                         // caught by the net: drops there
                st->phase = kNet;
                st->t0 = now;
                st->lunged = false;
                st->side = r;                                      // the other player serves next
            } else if (st->goal) {                                 // point to the hitter, who serves next
                st->phase = kPause;
                st->t0 = now;
                st->T = 1200;
                st->lunged = false;
                st->rally = uint8_t(fx.rng->range(5, 11));
                drift(st->pad[r], now, zone(fx), 1000);
                drift(st->pad[st->side], now, 4 * 256, 1000);
                showBall = false;
            } else {
                launch(fx, *st, r, st->x1, now, false);
            }
        }
    }

    if (st->phase == kNet) {                                       // two small bounces at the net, then gone
        const uint32_t en = now - st->t0;
        ball = st->x1;
        if (en < kNetDrop) {
            const uint32_t q = en * 256 / (kNetDrop / 2) + 128;
            const uint32_t p = q & 255;
            height = uint8_t(4 * p * (255 - p) / 255 * (en < kNetDrop / 2 ? 160 : 90) / 255);
            showBall = true;
        } else {
            st->phase = kPause;
            st->t0 = now;
            st->T = 1000;
            st->rally = uint8_t(fx.rng->range(5, 11));
            drift(st->pad[1 - st->side], now, zone(fx), 1000);
            drift(st->pad[st->side], now, 4 * 256, 1000);
        }
    }
    const bool netHit = st->phase == kNet && now - st->t0 < 250;
    fx.px[fx.n / 2] = netHit ? Rgb(220, 220, 220) : Rgb(60, 60, 60);   // the net, flashes when the ball hits it
    Rgb player[2] = {Rgb(200, 200, 200), Rgb(200, 200, 200)};      // each racket in its own palette colour
    if (fx.pal->cleanCount() > 0) {
        player[0] = fx.pal->clean(0).maxBright();
        player[1] = fx.pal->farClean(player[0]).maxBright();
        if (player[1].dist(player[0]) < 120) player[1] = Rgb(200, 200, 200);
    }
    for (uint8_t s = 0; s < 2; ++s) {                              // rackets: front LED + one behind it
        const int32_t f = place(fx, s, padAt(st->pad[s], now));
        box(fx, s == 0 ? f - 256 : f, 2, player[s].scaled(220));
    }
    if (showBall && st->phase == kFlight) {                         // trail: only when fast, short and faint
        const uint32_t e = now - st->t0;                           // the flight may have just restarted
        const int32_t head = ballAt(*st, e), prev = ballAt(*st, e > 20 ? e - 20 : 0);
        const int32_t v = (head > prev ? head - prev : prev - head) * 50 / 256;                    // LEDs per second
        const int32_t len = v > 50 ? (v - 50) * 256 / 20 : 0;      // 1/256 LED: 95 LED/s -> 2 LEDs, 170 -> 6
        const int32_t L = len > 6 * 256 ? 6 * 256 : len;
        const int32_t dir = head >= prev ? 1 : -1;
        for (int32_t d = 256; d <= L; d += 256) {                  // LEDs behind the ball, fading fast
            const int32_t i = (head - dir * d + 128) >> 8;
            if (i < 0 || i >= fx.n) continue;
            const int32_t f = 256 - d * 256 / (L + 256);           // 1 near the ball .. 0 at the end
            const Rgb c = Rgb(255, 170, 0).scaled(uint8_t(45 * f * f / 65536));
            Rgb& px = fx.px[i];                                    // only on the dark court, never over a racket or the net
            if (px.r + px.g + px.b < 30 || (px.b == 0 && px.g <= px.r && px.r < c.r)) px = c;
        }
    }
    if (showBall) dot(fx, ball, ballColor(height), true);
}
