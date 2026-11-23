// Garland firmware entry point: boot order and the frame loop.
#include <Arduino.h>

#include "config.h"
#include "scene/scene.h"
#include "led/output.h"

namespace {
Rgb bufA[MAX_LEDS];
Rgb bufB[MAX_LEDS];
uint8_t arena[FX_ARENA_BYTES] __attribute__((aligned(4)));
Scene scene;
uint8_t brightness = DEFAULT_BRIGHTNESS;
uint32_t lastFrame = 0;
uint32_t lastLog = 0;
uint32_t frames = 0;

void logScene() {
    char name[32];
    fx::name(scene.fxIndex(), name, sizeof name);
    const PaletteDef p = pal::def(scene.palIndex() < pal::count() ? scene.palIndex() : 0);
    char pname[32];
    strncpy_P(pname, p.name, sizeof pname - 1);
    pname[sizeof pname - 1] = 0;
    Serial.printf_P(PSTR("[scene] %s / %s\n"), name, pname);
}
}  // namespace

void setup() {
    // LEDs first: a strip powered together with the ESP shows garbage until the first frame
    output::begin(DEFAULT_LEDS);

    Serial.begin(115200);
    Serial.printf_P(PSTR("\n\ngarland %s, chip %06x, %u effects, %u palettes, heap %u\n"), FW_VERSION,
                    ESP.getChipId(), fx::count(), pal::count(), ESP.getFreeHeap());

    scene.begin(bufA, bufB, arena, sizeof arena, MAX_LEDS, RANDOM_REG32);
    scene.setLeds(DEFAULT_LEDS);
    scene.setSpeed(DEFAULT_SPEED);
    scene.next();
    logScene();
}

void loop() {
    const uint32_t now = millis();
    if (now - lastFrame < 1000 / FPS_MAX) return;   // loop() returning lets the Wi-Fi stack run
    lastFrame = now;

    const uint32_t changes = scene.changes();
    scene.render(now);
    output::show(scene, brightness);
    ++frames;
    if (scene.changes() != changes) logScene();

    if (now - lastLog >= 10000) {
        lastLog = now;
        const OutputStats& s = output::stats();
        Serial.printf_P(PSTR("[stat] fps %u, show %u us, %u mA, heap %u, arena peak %u\n"), frames / 10, s.showUs,
                        s.milliamps, ESP.getFreeHeap(), unsigned(scene.arenaPeak()));
        frames = 0;
    }
}
