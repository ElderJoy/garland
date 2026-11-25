#include "sys/elog.h"
#include <LittleFS.h>
#include <stdarg.h>

namespace elog {
namespace {

constexpr char kPath[] = "/log.txt";
constexpr char kOld[] = "/log.1";
constexpr char kSeq[] = "/boot.seq";
constexpr size_t kMaxBytes = 4096;   // then the file becomes /log.1 and a new one starts
uint32_t boot = 0;
bool ready = false;

}  // namespace

void begin() {
    if (File f = LittleFS.open(kSeq, "r")) { f.read(reinterpret_cast<uint8_t*>(&boot), sizeof boot); f.close(); }
    ++boot;
    if (File f = LittleFS.open(kSeq, "w")) { f.write(reinterpret_cast<const uint8_t*>(&boot), sizeof boot); f.close(); }
    ready = true;
    add("=== boot, reset reason: %s, free heap %u", ESP.getResetReason().c_str(), ESP.getFreeHeap());
}

void add(const char* fmt, ...) {
    char msg[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    const uint32_t ms = millis();
    char line[200];
    const int n = snprintf(line, sizeof line, "#%u %u.%01us %s\n", unsigned(boot), unsigned(ms / 1000), unsigned(ms / 100 % 10), msg);
    Serial.print(line);
    if (!ready || n <= 0) return;
    File f = LittleFS.open(kPath, "a");
    if (!f) return;
    const size_t size = f.size();
    f.write(reinterpret_cast<const uint8_t*>(line), strnlen(line, sizeof line));
    f.close();
    if (size > kMaxBytes) {
        LittleFS.remove(kOld);
        LittleFS.rename(kPath, kOld);
    }
}

void dump(Print& out) {
    for (const char* p : {kOld, kPath}) {
        File f = LittleFS.open(p, "r");
        if (!f) continue;
        uint8_t buf[256];
        while (const size_t n = f.read(buf, sizeof buf)) out.write(buf, n);
        f.close();
    }
}

void clear() {
    LittleFS.remove(kOld);
    LittleFS.remove(kPath);
    add("log cleared");
}

}  // namespace elog
