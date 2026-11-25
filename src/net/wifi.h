// Wi-Fi: joins the saved network (hidden networks included), opens the setup hotspot
// "Garland-XXXX" with a captive portal when there is no network or it cannot be reached,
// and wipes Wi-Fi after three quick power cycles.
#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <IPAddress.h>

namespace wifi {

void begin(const char* name);      // name → host name: "Living Room" → living-room.local
void rename(const char* name);
void loop();

bool apActive();
bool restartWanted();               // stuck offline: main loop restarts after saving settings
bool connected();
const char* apName();
IPAddress apIp();

void infoJson(JsonDocument& doc);       // GET /api/wifi
void scanJson(JsonDocument& doc);       // GET /api/scan (starts a scan when none is fresh)
bool save(const char* ssid, const char* pass, bool hidden);   // POST /api/wifi
void forget();
void retry();                           // POST /api/retry: try the saved network again now
void setupActivity();                   // a person is using the page over the setup hotspot

}  // namespace wifi
