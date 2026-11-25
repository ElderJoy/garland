// Device state: the saved settings, the playing scene and the commands that change them.
// Web, WebSocket and boot code go through here; nothing else writes settings.
#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include "scene/scene.h"

namespace app {

struct Config {
    char name[24] = "Garland";
    uint16_t leds = DEFAULT_LEDS;
    uint8_t order = 0;            // ColorOrder
    uint16_t limitMa = 0;         // 0 = no limit
    uint8_t bri = DEFAULT_BRIGHTNESS;
};

void begin();                     // load settings, start the LEDs and the scene
void loop();                      // render a frame when due, save settings when idle
void flush();                     // save pending settings now (before a restart)
uint32_t takeSaveUs();            // how long a settings save took since the last call (0 = none), for stall reports

const Config& config();
Scene& scene();
uint8_t brightness();

// commands (from the page)
void set(JsonObjectConst in);     // {"bri":80, "fx":"stars", ...} — see docs/04_api.md
void next();
void prev();
void calibrate(uint16_t n);
void testColor(const char* hex);   // nullptr / "" = end the test
void setCustom(uint8_t slot, JsonArrayConst colors);
void factoryReset();

// for the page
void stateJson(JsonDocument& doc);
void streamMeta(Print& out);
uint32_t version();               // bumps whenever state changes (page push)

}  // namespace app
