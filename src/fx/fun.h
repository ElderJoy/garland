// Drawing helpers for the character effects (src/fx/effects/fun_*.cpp): anti-aliased spans and a
// cartoon eye. Positions and widths are Q8, 256 = one LED, so things can sit and move between LEDs.
#pragma once

#include "fx/fx.h"

namespace fun {

// Colour c over [a, b) with partial coverage at both ends. add = light adds up (glows),
// otherwise it covers what is below (solid things).
inline void span(Fx& fx, int32_t a, int32_t b, Rgb c, bool add = false) {
    if (b <= a || fx.n == 0) return;
    int32_t i0 = a >> 8, i1 = (b - 1) >> 8;
    if (i0 < 0) i0 = 0;
    if (i1 > int32_t(fx.n) - 1) i1 = int32_t(fx.n) - 1;
    for (int32_t i = i0; i <= i1; ++i) {
        const int32_t lo = a > i * 256 ? a : i * 256;
        const int32_t hi = b < (i + 1) * 256 ? b : (i + 1) * 256;
        const int32_t cov = hi - lo;
        if (cov <= 0) continue;
        const uint8_t w = cov >= 256 ? 255 : uint8_t(cov);
        if (add) fx.px[i].add(c.scaled(w));
        else fx.px[i] = fx.px[i].lerp(c, w);
    }
}

// Centre x, total width w.
inline void blob(Fx& fx, int32_t x, int32_t w, Rgb c, bool add = false) { span(fx, x - w / 2, x + w / 2, c, add); }

// Move cur toward target by at most step.
inline int32_t approach(int32_t cur, int32_t target, int32_t step) {
    if (cur < target) return cur + step < target ? cur + step : target;
    return cur - step > target ? cur - step : target;
}

struct Eye {
    int32_t x = 0;          // centre, Q8
    int32_t w = 5 * 256;    // width when fully open, Q8
    uint8_t open = 255;     // 0 shut … 255 open; the lids close from both edges
    int16_t look = 0;       // pupil position, -256 (far left) … 256 (far right)
    int32_t pupil = 384;    // pupil width, Q8
    Rgb white = Rgb(150, 115, 75);   // warm white: a full white eye outshines the pupil
    Rgb iris = Rgb(0, 120, 255);
};

// Shut, the eye is a dim 1-LED lid line; opening, the white widens from the centre and the pupil
// shows only inside the open part.
inline void drawEye(Fx& fx, const Eye& e) {
    const int32_t hw = e.w / 2;
    const int32_t vis = int32_t(hw) * e.open / 255;
    if (vis < 128) blob(fx, e.x, 256, e.white.scaled(70));
    if (vis <= 0) return;
    span(fx, e.x - vis, e.x + vis, e.white);
    const int32_t ph = e.pupil / 2;
    const int32_t travel = hw - ph > 0 ? hw - ph : 0;
    const int32_t pc = e.x + travel * e.look / 256;
    int32_t a = pc - ph, b = pc + ph;
    if (a < e.x - vis) a = e.x - vis;
    if (b > e.x + vis) b = e.x + vis;
    span(fx, a, b, e.iris);
}

}  // namespace fun
