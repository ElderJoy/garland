// Garland firmware entry point: boot order and the main loop.
#include <Arduino.h>

#include "config.h"
#include "sys/elog.h"
#include "sys/app.h"
#include "net/wifi.h"
#include "net/web.h"
#include "net/peers.h"
#include "net/audio.h"

namespace {
char lastName[24];
}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.printf_P(PSTR("\n\ngarland %s, chip %06x, %u effects, %u palettes\n"), FW_VERSION, ESP.getChipId(),
                    fx::count(), pal::count());
    app::begin();   // LEDs, settings, first scene (mounts the file system)
    elog::begin();
    elog::add("firmware %s, name \"%s\", %u LEDs", FW_VERSION, app::config().name, unsigned(app::config().leds));
    strlcpy(lastName, app::config().name, sizeof lastName);
    wifi::begin(lastName);
    peers::begin();
    web::begin();
    Serial.printf_P(PSTR("[boot] heap %u\n"), ESP.getFreeHeap());
}

// Stall report: a loop pass (plus the Wi-Fi system time before it) over 60 ms shows as a stumble in the
// animation. The event log gets which part took the time, at most every 10 s (a log write costs flash time too).
constexpr uint32_t kStallUs = 60000, kStallLogMs = 10000;
uint32_t prevEnd = 0, stallLogAt = 0, stalls = 0, worstUs = 0;

void loop() {
    const uint32_t t0 = micros(), sys = prevEnd ? t0 - prevEnd : 0;
    wifi::loop();
    const uint32_t t1 = micros();
    web::loop();
    const uint32_t t2 = micros();
    peers::loop(app::config().name);
    const uint32_t t3 = micros();
    audio::loop();
    const uint32_t t4 = micros();
    app::loop();
    const uint32_t t5 = micros(), saveUs = app::takeSaveUs(), total = sys + (t5 - t0);
    if (total > kStallUs) {
        ++stalls;
        if (total > worstUs) worstUs = total;
        if (millis() - stallLogAt > kStallLogMs) {
            stallLogAt = millis();
            elog::add("stall %u ms: system %u, wifi %u, web %u, peers %u, audio %u, leds+settings %u (settings save %u) | %u stalls, worst %u ms since last report",
                      unsigned(total / 1000), unsigned(sys / 1000), unsigned((t1 - t0) / 1000), unsigned((t2 - t1) / 1000), unsigned((t3 - t2) / 1000),
                      unsigned((t4 - t3) / 1000), unsigned((t5 - t4) / 1000), unsigned(saveUs / 1000), unsigned(stalls), unsigned(worstUs / 1000));
            stalls = 0;
            worstUs = 0;
        }
    }
    if (strcmp(lastName, app::config().name)) {   // renamed from the page: new name.local address
        strlcpy(lastName, app::config().name, sizeof lastName);
        wifi::rename(lastName);
    }
    if (wifi::restartWanted()) {
        app::flush();
        elog::add("restart (Wi-Fi)");
        delay(50);
        ESP.restart();
    }
    prevEnd = micros();
}
