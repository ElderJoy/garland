#include "net/wifi.h"
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <DNSServer.h>
#include <LittleFS.h>
#include "sys/elog.h"
extern "C" {
#include <lwip/netif.h>
#include <lwip/dhcp.h>   // DHCP client state, for the event log only
}

namespace wifi {
namespace {

constexpr char kPath[] = "/wifi.json";
constexpr char kBootPath[] = "/boot.cnt";
constexpr uint32_t kApAfterMs = 20000;       // saved network unreachable this long → setup hotspot
constexpr uint32_t kRetryMs = 60000;         // with the hotspot up, retry the network this often (only when nobody is on the hotspot)
constexpr uint32_t kApLingerMs = 120000;     // joined while the hotspot was up: keep it this long so the page can show the address
constexpr uint32_t kSavedRestartMs = 1500;   // network saved → restart this soon (the page gets its reply first)
constexpr uint32_t kBootStableMs = 10000;    // uptime that counts as "not a quick power cycle"
constexpr uint8_t kResetCycles = 3;
constexpr uint32_t kSetupIdleMs = 180000;   // hotspot counts as "in use" this long after the last page request on it
constexpr uint32_t kTrialMs = 15000;         // a retry runs with the hotspot off this long, then the hotspot returns
constexpr uint32_t kStuckMs = 180000;        // offline this long (nobody setting up) → restart; doubles per restart, up to 24 min
constexpr uint32_t kSlowJoinMs = 10000;      // not joined this long into a join → one status line in the event log
// Last-resort watchdog: a restart resets the whole SDK Wi-Fi state. The restart count survives in RTC memory (not a power cut).
constexpr uint32_t kRtcSlot = 96, kRtcMagic = 0x6A71F00E;
struct RtcCount { uint32_t magic, n; };

char ssid[33] = "";
char pass[65] = "";
bool hidden = false;
char host[32] = "garland";
char ap[20] = "";
const IPAddress kApIp(192, 168, 4, 1);

DNSServer dns;
WiFiEventHandler onDisc, onConn;
uint8_t lastReason = 0;      // SDK disconnect reason of the last failed attempt
uint16_t attempts = 0;
// The garland never joins with its hotspot up (the radio would follow the router's channel and drop the phone on the
// hotspot): a saved network restarts it into a plain join, and retries switch the hotspot off for a short trial.
bool apTrial = false, retryNow = false;
volatile uint8_t sdkReason = 0;   // set by the SDK callback; logged from loop() (no flash writes in callbacks)
uint8_t loggedReason = 0;
uint32_t restartAt = 0;
// join steps for the log: the router accepted us (link up) but no address yet = it drops our traffic, not a refusal
volatile uint8_t linkCh = 0;
volatile bool linkNew = false;
uint8_t linkBssid[6];
bool slowLogged = false;
// Linked but no address: the router (ASUS, 2026-11-25) sometimes links us after a restart and then drops all our traffic
// for 1-5 min (no DHCP offer; the last address got no ARP reply and the PC could not reach it either). The password is
// right then, so the hotspot would only add freezes: re-join every 30 s instead, until the router lets us in.
constexpr uint32_t kRelinkMs = 30000;

// lwIP DHCP client state of the station interface, for the log (-1 = none)
int dhcpState() {
    for (netif* n = netif_list; n; n = n->next)
        if (n->num == STATION_IF) { const dhcp* d = netif_dhcp_data(n); return d ? d->state : -1; }
    return -1;
}

const char* reasonText(uint8_t r) {
    switch (r) {
    case 0: return "";
    case WIFI_DISCONNECT_REASON_NO_AP_FOUND: return "network not found (name wrong, out of range, or 5 GHz only)";
    case WIFI_DISCONNECT_REASON_AUTH_FAIL:
    case WIFI_DISCONNECT_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_DISCONNECT_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_DISCONNECT_REASON_MIC_FAILURE: return "wrong password (or WPA3-only network)";
    // an ASUS router answers a wrong password with AUTH_EXPIRE (tested 2026-11-25)
    case WIFI_DISCONNECT_REASON_AUTH_EXPIRE: return "router refused the connection (often a wrong password)";
    case WIFI_DISCONNECT_REASON_ASSOC_FAIL:
    case WIFI_DISCONNECT_REASON_ASSOC_EXPIRE: return "router refused the connection";
    case WIFI_DISCONNECT_REASON_BEACON_TIMEOUT: return "signal lost";
    default: return "connection failed";
    }
}
bool apOn = false, wasConnected = false, mdnsOn = false, bootCleared = false;
uint32_t lostSince = 0, apSince = 0, joinedAt = 0, retryAt = 0;

uint32_t scanAt = 0, setupAt = 0, offSince = 0;
bool restartDue = false;
RtcCount rtc{};
void rtcSave() { ESP.rtcUserMemoryWrite(kRtcSlot, reinterpret_cast<uint32_t*>(&rtc), sizeof rtc); }

// phones that once used the hotspot rejoin it by themselves, so "a station is attached" does not
// mean someone is setting up; only real page requests over the hotspot hold off retries and closing
bool setupBusy() { return setupAt && millis() - setupAt < kSetupIdleMs; }

void loadCreds() {
    File f = LittleFS.open(kPath, "r");
    if (!f) return;
    JsonDocument d;
    if (!deserializeJson(d, f)) {
        strlcpy(ssid, d["ssid"] | "", sizeof ssid);
        strlcpy(pass, d["pass"] | "", sizeof pass);
        hidden = d["hidden"] | false;
    }
    f.close();
}

// three boots that each die within 10 s → forget Wi-Fi (recovery without a serial cable)
bool quickPowerCycles() {
    // only power-ups and the reset pin count; restarts (OTA, reboot, stuck-restart) and crashes never wipe Wi-Fi
    const uint32_t why = ESP.getResetInfoPtr()->reason;
    if (why != REASON_DEFAULT_RST && why != REASON_EXT_SYS_RST) return false;
    uint8_t n = 0;
    if (File f = LittleFS.open(kBootPath, "r")) { n = uint8_t(f.read()); f.close(); }
    if (n > kResetCycles) n = 0;
    ++n;
    if (File f = LittleFS.open(kBootPath, "w")) { f.write(n >= kResetCycles ? 0 : n); f.close(); }
    return n >= kResetCycles;
}

void startAp() {
    if (apOn) return;
    if (*ssid) WiFi.disconnect(false);   // stop the background join: it hops channels and drops phones on the hotspot
    WiFi.mode(WIFI_AP_STA);              // STA side stays on for network scans
    WiFi.softAPConfig(kApIp, kApIp, IPAddress(255, 255, 255, 0));
    WiFi.softAP(ap);
    dns.setErrorReplyCode(DNSReplyCode::NoError);
    dns.start(53, "*", kApIp);
    apOn = true;
    apSince = millis();
    retryAt = millis() + kRetryMs;
    elog::add("wifi: setup hotspot %s on (saved network: %s, last reason %u %s)", ap, *ssid ? ssid : "none", lastReason, reasonText(lastReason));
}

void stopAp() {
    if (!apOn) return;
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apOn = false;
    elog::add("wifi: setup hotspot off");
}

void join(bool staOnly = false) {
    if (!*ssid) return;
    if (staOnly && apOn) { stopAp(); apTrial = true; }
    WiFi.mode(apOn ? WIFI_AP_STA : WIFI_STA);
    // no scan match needed: begin() probes for the SSID directly, so hidden networks work
    WiFi.begin(ssid, pass);
    lostSince = millis();
    slowLogged = false;
    linkCh = 0;
    ++attempts;
    elog::add("wifi: joining \"%s\"%s, attempt %u%s", ssid, hidden ? " (hidden)" : "", attempts, apTrial ? ", hotspot off for a trial" : "");
}

void slug(const char* name, char* out, size_t size) {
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

void startMdns() {
    if (mdnsOn) MDNS.end();
    mdnsOn = MDNS.begin(host);
    if (mdnsOn) MDNS.addService("http", "tcp", 80);
}

}  // namespace

void rename(const char* name) {
    slug(name, host, sizeof host);
    WiFi.hostname(host);
    if (connected()) startMdns();
}

void begin(const char* name) {
    slug(name, host, sizeof host);
    snprintf_P(ap, sizeof ap, PSTR("Garland-%04X"), unsigned(ESP.getChipId() & 0xFFFF));
    WiFi.persistent(false);              // credentials live in /wifi.json, not in the SDK flash area
    WiFi.setAutoReconnect(true);
    WiFi.setSleepMode(WIFI_NONE_SLEEP);  // steady latency for the page; the LEDs draw far more anyway
    // 802.11g only: this ASUS router (2026-11-26) links ESP8266s in 802.11n mode but then drops all their traffic,
    // so no DHCP offer ever arrives, while a PC on the same 2.4 GHz radio gets an address at once
    WiFi.setPhyMode(WIFI_PHY_MODE_11G);
    WiFi.hostname(host);
    onDisc = WiFi.onStationModeDisconnected([](const WiFiEventStationModeDisconnected& e) {
        if (e.reason == WIFI_DISCONNECT_REASON_ASSOC_LEAVE) return;   // our own disconnect before a retry: keep the real reason
        sdkReason = e.reason;
        linkCh = 0;
    });
    onConn = WiFi.onStationModeConnected([](const WiFiEventStationModeConnected& e) {
        memcpy(linkBssid, e.bssid, 6);
        linkCh = e.channel;
        linkNew = true;
    });
    if (!ESP.rtcUserMemoryRead(kRtcSlot, reinterpret_cast<uint32_t*>(&rtc), sizeof rtc) || rtc.magic != kRtcMagic) rtc = {kRtcMagic, 0};
    LittleFS.remove(F("/net.bin"));   // left by a test build of 2026-11-25 (last-address fallback: the router ignored it too)
    offSince = millis();
    loadCreds();
    elog::add("wifi: saved network %s%s, password %u chars, restart count %u", *ssid ? ssid : "none", hidden ? " (hidden)" : "",
              unsigned(strlen(pass)), unsigned(rtc.n));
    if (quickPowerCycles()) {
        elog::add("wifi: 3 quick power cycles: Wi-Fi settings wiped");
        forget();
    }
    if (*ssid) join();
    else startAp();
}

void loop() {
    const uint32_t now = millis();
    if (!bootCleared && now > kBootStableMs) {
        bootCleared = true;
        if (File f = LittleFS.open(kBootPath, "w")) { f.write(uint8_t(0)); f.close(); }
    }
    if (apOn) dns.processNextRequest();
    if (restartAt && int32_t(now - restartAt) >= 0) { restartAt = 0; restartDue = true; return; }
    if (sdkReason) {
        lastReason = sdkReason;
        sdkReason = 0;
        if (lastReason != loggedReason) {
            loggedReason = lastReason;
            elog::add("wifi: not connected, reason %u %s", lastReason, reasonText(lastReason));
        }
    }
    if (retryNow) {
        retryNow = false;
        WiFi.disconnect(false);
        wasConnected = false;
        join(true);
        return;   // join() restarted the clocks after `now` was read: the checks below would see them as long expired
    }
    if (mdnsOn) MDNS.update();

    const bool up = WiFi.status() == WL_CONNECTED;
    if (linkNew) {
        linkNew = false;
        elog::add("wifi: router %02x:%02x:%02x:%02x:%02x:%02x accepted us on channel %u, asking for an address", linkBssid[0], linkBssid[1],
                  linkBssid[2], linkBssid[3], linkBssid[4], linkBssid[5], unsigned(linkCh));
    }
    if (!up && *ssid && !slowLogged && now - lostSince > kSlowJoinMs) {
        slowLogged = true;
        static const char* const st[] = {"idle", "connecting", "wrong password", "network not found", "failed", "got address"};
        const uint8_t c = wifi_station_get_connect_status();
        // DHCP states: 6 selecting = no offer from the router yet, 1 requesting = offer seen, no ack, 12 backing off
        elog::add("wifi: no connection 10 s into the join: SDK status %u %s, link %s, RSSI %d, DHCP state %d", unsigned(c), c < 6 ? st[c] : "?",
                  linkCh ? "up" : "never up", WiFi.RSSI(), dhcpState());
    }
    if (up && !wasConnected) {
        joinedAt = now;
        lastReason = 0;
        loggedReason = 0;
        elog::add("wifi: connected to %s after %u s, %s, RSSI %d, channel %u, http://%s.local", ssid, unsigned((now - lostSince) / 1000),
                  WiFi.localIP().toString().c_str(), WiFi.RSSI(), WiFi.channel(), host);
        startMdns();
        if (rtc.n) { rtc.n = 0; rtcSave(); }
    } else if (!up && wasConnected) {
        lostSince = now;
        offSince = now;
        elog::add("wifi: connection lost");
    }
    wasConnected = up;

    if (!*ssid) { offSince = now; return; }   // setup hotspot only; the offline clock starts when a network is saved
    const uint32_t wait = kStuckMs << (rtc.n < 3 ? rtc.n : 3);   // 3, 6, 12, then 24 min
    if (!up && !apTrial && !setupBusy() && now - offSince > wait) {
        ++rtc.n;
        rtcSave();
        elog::add("wifi: offline for %u s, restarting (restart count %u)", unsigned((now - offSince) / 1000), unsigned(rtc.n));
        restartDue = true;   // main loop saves pending settings first
        return;
    }
    if (apTrial && (up || linkCh)) apTrial = false;   // joined, or linked (password right): the hotspot stays off
    if (apTrial && now - lostSince > kTrialMs) { apTrial = false; startAp(); }
    if (!up && !apOn && !apTrial && linkCh && now - lostSince > kRelinkMs) {
        elog::add("wifi: linked for %u s but the router sends nothing back: joining again", unsigned((now - lostSince) / 1000));
        join();
        return;
    }
    if (!up && !apOn && !apTrial && !linkCh && now - lostSince > kApAfterMs) startAp();
    if (up && apOn && now - joinedAt > kApLingerMs && !setupBusy()) stopAp();
    // retrying moves the radio to the network's channel and drops phones on the hotspot: not while someone sets up
    if (!up && apOn && int32_t(now - retryAt) >= 0) {
        retryAt = now + kRetryMs;
        if (!setupBusy()) join(true);
        else elog::add("wifi: retry skipped, someone is on the setup page");
    }
}

bool apActive() { return apOn; }
bool restartWanted() { return restartDue; }
bool connected() { return WiFi.status() == WL_CONNECTED; }
const char* apName() { return ap; }
IPAddress apIp() { return kApIp; }

void infoJson(JsonDocument& d) {
    const bool up = connected();
    d["mode"] = apOn ? (up ? "ap+sta" : "ap") : "sta";
    d["ssid"] = ssid;
    d["hidden"] = hidden;
    d["connected"] = up;
    d["ip"] = up ? WiFi.localIP().toString() : String();
    d["rssi"] = up ? WiFi.RSSI() : 0;
    d["apName"] = ap;
    d["attempts"] = attempts;
    d["reason"] = lastReason;   // SDK code, for anything reasonText() calls "connection failed"
    d["error"] = up ? "" : reasonText(lastReason);
    d["setupBusy"] = setupBusy();
    d["host"] = host;
}

void scanJson(JsonDocument& d) {
    const int8_t s = WiFi.scanComplete();
    if (s == WIFI_SCAN_RUNNING) { d["busy"] = true; return; }
    if (s < 0 || millis() - scanAt > 30000) {   // no results, or stale: scan again
        WiFi.scanDelete();
        WiFi.scanNetworks(true, false);          // async, hidden networks not listed
        scanAt = millis();
        d["busy"] = true;
        return;
    }
    JsonArray nets = d["nets"].to<JsonArray>();
    for (int i = 0; i < s; ++i) {
        const String name = WiFi.SSID(i);
        if (!name.length()) continue;
        bool dup = false;   // one row per name (mesh networks have several access points)
        for (JsonObject n : nets)
            if (name == n["ssid"].as<const char*>()) {
                dup = true;
                if (WiFi.RSSI(i) > n["rssi"].as<int>()) n["rssi"] = WiFi.RSSI(i);
            }
        if (dup) continue;
        JsonObject n = nets.add<JsonObject>();
        n["ssid"] = name;
        n["rssi"] = WiFi.RSSI(i);
        n["open"] = WiFi.encryptionType(i) == ENC_TYPE_NONE;
    }
}

bool save(const char* newSsid, const char* newPass, bool isHidden) {
    if (!newSsid || !*newSsid || strlen(newSsid) > 32 || (newPass && strlen(newPass) > 64)) return false;
    strlcpy(ssid, newSsid, sizeof ssid);
    strlcpy(pass, newPass ? newPass : "", sizeof pass);
    hidden = isHidden;
    JsonDocument d;
    d["ssid"] = ssid;
    d["pass"] = pass;
    d["hidden"] = hidden;
    File f = LittleFS.open(kPath, "w");
    if (!f) { elog::add("setup: cannot write %s", kPath); return false; }
    const size_t n = serializeJson(d, f);
    f.close();
    elog::add("setup: network %s%s saved (password %u chars, %u bytes written); restarting to join it", ssid, hidden ? " (hidden)" : "",
              unsigned(strlen(pass)), unsigned(n));
    // join after a clean restart: no hotspot, no channel conflict, the same path as every boot
    rtc.n = 0;
    slowLogged = true;   // no join is running until the restart: no '10 s into the join' line
    rtcSave();
    offSince = millis();   // the stuck-restart clock starts again for the new network
    restartAt = millis() + kSavedRestartMs;
    if (!restartAt) restartAt = 1;
    return true;
}

void retry() {
    elog::add("setup: retry pressed");
    retryNow = true;
}

void setupActivity() {
    if (!setupBusy()) elog::add("setup: someone opened the setup page over the hotspot");
    setupAt = millis();
    if (!setupAt) setupAt = 1;
}

void forget() {
    elog::add("wifi: saved network forgotten");
    LittleFS.remove(kPath);
    ssid[0] = pass[0] = 0;
    hidden = false;
    WiFi.disconnect(true);
}

}  // namespace wifi

// Every restart (ours, the page's and the firmware updater's) goes through the SDK's system_restart, wrapped at link
// time (-Wl,--wrap=system_restart). Leaving the router cleanly first: after an abrupt restart an ASUS router dropped
// our traffic for minutes (event log 2026-11-25: updates 0 of 3 rejoined before this, 7 of 9 after; it lowers the
// failure rate but does not remove it, see kRelinkMs).
extern "C" void __real_system_restart();
extern "C" void __wrap_system_restart() {
    if (wifi_station_get_connect_status() != STATION_IDLE) {
        wifi_station_disconnect();
        delay(100);   // let the SDK send the deauth frame
    }
    __real_system_restart();
}
