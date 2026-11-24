#include "net/audio.h"
#include <ESP8266WiFi.h>
#include <WiFiUdp.h>

namespace audio {
namespace {

constexpr uint32_t kStaleMs = 1000;
const IPAddress kGroup(239, 0, 0, 1);

WiFiUDP udp;
bool open = false;
AudioFrame fr;
uint32_t lastAt = 0;

}  // namespace

void loop() {
    const bool up = WiFi.status() == WL_CONNECTED;
    if (up && !open) open = udp.beginMulticast(WiFi.localIP(), kGroup, kPort);
    if (!up && open) { udp.stop(); open = false; }
    if (open) {
        for (uint8_t k = 0; k < 4; ++k) {   // a sender runs at ~50 packets/s; drain a few per loop
            const int size = udp.parsePacket();
            if (size <= 0) break;
            uint8_t buf[kPacketV2];
            if (size != int(kPacketV2)) { udp.flush(); continue; }
            if (udp.read(buf, sizeof buf) == int(kPacketV2) && parse(buf, kPacketV2, fr)) lastAt = millis();
        }
    }
    const bool act = lastAt && millis() - lastAt < kStaleMs;
    if (fr.active && !act) {   // sender gone: effects fall back to their idle look
        fr.vol = fr.volRaw = 0;
        fr.peak = false;
        memset(fr.bands, 0, sizeof fr.bands);
    }
    fr.active = act;
}

void feed(const uint8_t* p, size_t len) { if (parse(p, len, fr)) lastAt = millis(); }

const AudioFrame& frame() { return fr; }
bool active() { return fr.active; }

}  // namespace audio
