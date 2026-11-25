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

void loop() {
    wifi::loop();
    web::loop();
    peers::loop(app::config().name);
    audio::loop();
    app::loop();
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
}
