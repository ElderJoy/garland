#include "net/peers.h"
#include <ESP8266WiFi.h>
#include <WiFiUdp.h>

namespace peers {
namespace {

constexpr uint16_t kPort = 4210;
constexpr uint32_t kBeaconMs = 5000;
constexpr uint32_t kExpireMs = 20000;
constexpr uint8_t kMax = 16;

struct Peer {
    uint32_t chip = 0;
    uint32_t ip = 0;
    uint32_t seen = 0;
    char name[24] = "";
};

WiFiUDP udp;
Peer table[kMax];
uint32_t ver = 1, lastBeacon = 0;
bool open = false;
char myId[8];

void beacon(const char* myName) {
    JsonDocument d;
    d["g"] = 1;
    d["id"] = myId;
    d["name"] = myName;
    char buf[96];
    const size_t len = serializeJson(d, buf, sizeof buf);
    IPAddress bcast = WiFi.localIP();
    const IPAddress mask = WiFi.subnetMask();
    for (uint8_t i = 0; i < 4; ++i) bcast[i] = WiFi.localIP()[i] | uint8_t(~mask[i]);
    udp.beginPacket(bcast, kPort);
    udp.write(reinterpret_cast<const uint8_t*>(buf), len);
    udp.endPacket();
}

void receive() {
    const int size = udp.parsePacket();
    if (size <= 0) return;
    char buf[128];
    const int len = udp.read(buf, sizeof buf - 1);
    if (len <= 0) return;
    buf[len] = 0;
    JsonDocument d;
    if (deserializeJson(d, buf) || d["g"] != 1) return;
    const uint32_t chip = strtoul(d["id"] | "0", nullptr, 16);
    if (!chip || chip == ESP.getChipId()) return;
    const uint32_t ip = udp.remoteIP();
    const char* name = d["name"] | "Garland";
    Peer* slot = nullptr;
    for (Peer& p : table) if (p.chip == chip) slot = &p;
    if (!slot) for (Peer& p : table) if (!p.chip) { slot = &p; break; }
    if (!slot) return;
    if (slot->chip != chip || slot->ip != ip || strcmp(slot->name, name)) ++ver;
    slot->chip = chip;
    slot->ip = ip;
    strlcpy(slot->name, name, sizeof slot->name);
    slot->seen = millis();
}

}  // namespace

void begin() { snprintf_P(myId, sizeof myId, PSTR("%06x"), unsigned(ESP.getChipId())); }

void loop(const char* myName) {
    const bool up = WiFi.status() == WL_CONNECTED;
    if (up && !open) open = udp.begin(kPort);
    if (!up && open) { udp.stop(); open = false; }
    if (!open) return;
    receive();
    const uint32_t now = millis();
    if (now - lastBeacon >= kBeaconMs || !lastBeacon) { lastBeacon = now; beacon(myName); }
    for (Peer& p : table)
        if (p.chip && now - p.seen > kExpireMs) { p.chip = 0; ++ver; }
}

void listJson(JsonDocument& d, const char* myName) {
    d["t"] = "peers";
    JsonArray list = d["list"].to<JsonArray>();
    JsonObject me = list.add<JsonObject>();
    me["id"] = myId;
    me["name"] = myName;
    me["ip"] = WiFi.localIP().toString();
    me["self"] = true;
    char id[8];
    for (const Peer& p : table) {
        if (!p.chip) continue;
        JsonObject o = list.add<JsonObject>();
        snprintf_P(id, sizeof id, PSTR("%06x"), unsigned(p.chip));
        o["id"] = id;
        o["name"] = p.name;
        o["ip"] = IPAddress(p.ip).toString();
        o["self"] = false;
    }
}

uint32_t version() { return ver; }

}  // namespace peers
