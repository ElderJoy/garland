// Output brightness curve of the ESPurna garland (scene.h:112-121), verbatim.
// Applied per channel in led/output; also used to linearise F_PREGAMMA palettes.
#pragma once

#include "platform.h"

extern const uint8_t kBriCurve[256] PROGMEM;
