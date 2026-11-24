// Sound data for effects. The garland cannot hear by itself: another device (a WLED "ear" with a
// microphone, or tools/audio_sender.py on a PC) sends WLED Audio Sync packets over Wi-Fi and
// net/audio.cpp keeps the latest one here. The parser lives here so the host tests can feed it.
#pragma once

#include "platform.h"

struct AudioFrame {
    bool active = false;      // a packet arrived within the last second
    uint8_t vol = 0;          // smoothed volume, 0..255
    uint8_t volRaw = 0;       // unsmoothed volume, 0..255
    bool peak = false;        // the sender detected a beat in the latest packet
    uint8_t bands[16] = {};   // 16 frequency bands, bass → treble, 0..255
    uint16_t peakHz = 0;      // dominant frequency
    uint32_t seq = 0;         // bumps on every packet (effects use it to catch a new beat once)
};

namespace audio {

constexpr uint16_t kPort = 11988;      // WLED Audio Sync, multicast 239.0.0.1
constexpr size_t kPacketV2 = 44;

// WLED Audio Sync v2 (header "00002"): fills out and returns true, or leaves out untouched
bool parse(const uint8_t* p, size_t len, AudioFrame& out);

}  // namespace audio
