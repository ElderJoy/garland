// Event log in flash: what the garland did with Wi-Fi, setup and restarts, kept across restarts
// (two files of ~4 KB). GET /api/log shows it; every line also goes to the serial port.
#pragma once

#include <Arduino.h>

namespace elog {

void begin();                                   // after LittleFS is mounted; logs the boot and its reset reason
void add(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void dump(Print& out);                          // older file first
void clear();

}  // namespace elog
