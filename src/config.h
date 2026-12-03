// Garland firmware — every build constant in one place.
#pragma once

#define FW_VERSION          "0.5.0-review.3"
// 1 = review build: effects named by similar group / redesign pair (see fx/effects.def)
#define FX_REVIEW_NAMES     1

#ifndef LED_PIN
#define LED_PIN             2       // ESP-01S RGB board SIG pin = GPIO2 = UART1 TX (fixed for the UART method)
#endif
#ifndef MAX_LEDS
#define MAX_LEDS            600     // buffers are sized for this once at boot
#endif
#define DEFAULT_LEDS        100

#define FPS_MAX             50      // frame cap; 600 LEDs physically allow ~54
#define FADE_MS             1000    // crossfade between scenes (same as the ESPurna garland)
#define FX_ARENA_BYTES      4096    // per-effect state; must hold 6 B/LED for the ported effects

#define ROTATE_MIN_MS       15000   // random scene duration, as in the ESPurna garland
#define ROTATE_MAX_MS       30000
#define ROTATE_BUSY_MAX_MS  20000   // max extra wait for an effect that is mid-cycle

#define DEFAULT_BRIGHTNESS  150
#define DEFAULT_SPEED       128     // 1.0x
