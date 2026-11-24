// Measures how each effect behaves (not a pass/fail test): pio test -e native -f test_metrics -v
//   lit    — share of LEDs visibly on
//   move   — mean colour change per LED per frame (0..765 scale → %)
//   jump   — share of LED-frames that change abruptly (> 96 of 765 in one frame)
//   edge   — mean colour step between neighbouring LEDs (sharp vs smooth)
#include <unity.h>
#include <vector>
#include <stdio.h>
#include "fx/fx.h"

static void measure() {
    const uint16_t n = 150;
    const uint32_t frames = 1500;
    for (uint8_t e = 0; e < fx::count(); ++e) {
        std::vector<Rgb> px(n), prev(n);
        std::vector<uint8_t> arena(FX_ARENA_BYTES);
        Palette pal;
        pal.load(uint8_t(pal::find(fx::def(e).defPal)));
        Rng rng(1234);
        Fx fx;
        fx.arena = arena.data(); fx.arenaSize = arena.size(); fx.rng = &rng; fx.pal = &pal;
        fx.start(px.data(), n);
        fx.intensity = fx::def(e).defIntensity;
        double lit = 0, move = 0, jump = 0, edge = 0; uint32_t cnt = 0;
        for (uint32_t f = 0; f < frames; ++f) {
            fx.dt = 20; fx.now += 20; fx.beginFrame(); fx::def(e).fn(fx); ++fx.call;
            if (f < 250) { prev = px; continue; }   // skip the first 5 s
            for (uint16_t i = 0; i < n; ++i) {
                const Rgb& c = px[i];
                if (c.r + c.g + c.b > 40) lit += 1;
                const int d = c.dist(prev[i]);
                move += d; if (d > 96) jump += 1;
                if (i) edge += c.dist(px[i - 1]);
            }
            ++cnt; prev = px;
        }
        const double t = double(cnt) * n;
        char nm[40]; fx::name(e, nm, sizeof nm);
        printf("METRIC %-14s %-16s lit %5.1f move %6.2f jump %6.2f edge %6.2f\n", fx::def(e).id, nm,
               100 * lit / t, 100 * move / t / 765, 100 * jump / t, 100 * edge / t / 765);
    }
}

int main() { UNITY_BEGIN(); RUN_TEST(measure); return UNITY_END(); }
