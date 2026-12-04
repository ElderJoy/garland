// The only code that touches the LED strip: brightness curve, power limit, colour order, glitter.
#pragma once

#include "platform.h"
#include "scene/scene.h"

enum class ColorOrder : uint8_t { GRB, RGB, BRG, RBG, GBR, BGR };

struct OutputStats {
    uint16_t milliamps = 0;   // estimated strip current of the last frame (after limiting)
    bool limited = false;     // power limit scaled the last frame down
    uint32_t showUs = 0;      // time spent sending the last frame
};

namespace output {
void begin(uint16_t leds);          // creates the driver; clears the strip at once (no boot flash)
void setLeds(uint16_t leds);        // re-creates the driver for a new count
void setOrder(ColorOrder o);
void setPowerLimit(uint16_t ma);    // 0 = no limit
// compose and send one frame; returns false when the frame was identical and not sent
bool show(const Scene& scene, uint8_t brightness);
bool stale();   // a setting changed since the last frame went out (order, power limit, LED count): send again
const OutputStats& stats();
}  // namespace output
