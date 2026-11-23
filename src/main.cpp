// Garland firmware entry point: boot order and the main loop.
#include <Arduino.h>

#include "config.h"
#include "sys/app.h"
#include "net/wifi.h"
#include "net/web.h"
#include "net/peers.h"

namespace {
// "Living Room Tree" → "living-room-tree" (the name.local address)
void hostname(const char* name, char* out, size_t size) {
    size_t k = 0;
    for (const char* p = name; *p && k + 1 < size; ++p) {
        char c = *p;
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out[k++] = c;
        else if (k && out[k - 1] != '-') out[k++] = '-';
    }
    while (k && out[k - 1] == '-') --k;
    out[k] = 0;
    if (!k) strlcpy(out, "garland", size);
}
}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.printf_P(PSTR("\n\ngarland %s, chip %06x, %u effects, %u palettes\n"), FW_VERSION, ESP.getChipId(),
                    fx::count(), pal::count());
    app::begin();   // LEDs, settings, first scene
    char host[32];
    hostname(app::config().name, host, sizeof host);
    wifi::begin(host);
    peers::begin();
    web::begin();
    Serial.printf_P(PSTR("[boot] heap %u\n"), ESP.getFreeHeap());
}

void loop() {
    wifi::loop();
    web::loop();
    peers::loop(app::config().name);
    app::loop();
}
