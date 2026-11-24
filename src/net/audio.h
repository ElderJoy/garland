// Receives WLED Audio Sync packets (multicast 239.0.0.1:11988, unicast to the garland works too)
// while connected to the home network. The latest one is handed to the sound effects.
#pragma once

#include "fx/audio.h"

namespace audio {

void loop();
const AudioFrame& frame();
bool active();          // a packet within the last second

}  // namespace audio
