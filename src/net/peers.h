// Finds the other garlands on the LAN: every device broadcasts a small UDP beacon on port 4210
// every 5 s and keeps a table of the ones it hears (gone after 20 s of silence).
#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

namespace peers {
void begin();
void loop(const char* myName);
void listJson(JsonDocument& doc, const char* myName);   // {"t":"peers","list":[...]}, this device first
uint32_t version();                 // bumps when the list changes
}  // namespace peers
