#include "net/web.h"
#include "net/audio.h"
#include <ESP8266WebServer.h>
#include <ESP8266HTTPUpdateServer.h>
#include <WebSocketsServer.h>
#include <ArduinoJson.h>

#if !FX_MINI   // the stepping-stone image leaves the page out so it fits beside a big running image
#include "net/ui_gz.h"
#endif
#include "net/wifi.h"
#include "net/peers.h"
#include "sys/app.h"
#include "sys/elog.h"
#if FX_REVIEW_NAMES
#include <new>
#include "fx/fx.h"
#include "pal/palette.h"
#endif

namespace web {
namespace {

ESP8266WebServer server(80);
ESP8266HTTPUpdateServer updater;
WebSocketsServer ws(81);

uint32_t sentVer = 0, sentPeers = 0, lastPush = 0, rebootAt = 0;
constexpr uint32_t kPushMinMs = 200;      // ≤ 5 state messages per second
constexpr uint32_t kPushIdleMs = 5000;    // refresh current / countdown now and then
constexpr size_t kMaxMsg = 2048;         // a set button sends every effect and palette id: 1.1 KB with all on (2026-11-25)

// collects small prints into ~1 KB chunks for a chunked HTTP reply
class ChunkPrint : public Print {
public:
    size_t write(uint8_t c) override {
        buf_[len_++] = char(c);
        if (len_ == sizeof buf_) flush();
        return 1;
    }
    void flush() override {
        if (len_) server.sendContent(buf_, len_);
        len_ = 0;
    }
private:
    char buf_[1024];
    size_t len_ = 0;
};

void sendJson(const JsonDocument& d, int code = 200) {
    String s;
    serializeJson(d, s);
    server.sendHeader(F("Access-Control-Allow-Origin"), F("*"));
    server.sendHeader(F("Cache-Control"), F("no-store"));
    server.send(code, F("application/json"), s);
}

void sendOk() {
    JsonDocument d;
    d["ok"] = true;
    sendJson(d);
}

bool body(JsonDocument& d) {
    if (!server.hasArg(F("plain")) || server.arg(F("plain")).length() > kMaxMsg) return false;
    return !deserializeJson(d, server.arg(F("plain")));
}

void broadcastState() {
    JsonDocument d;
    app::stateJson(d);
    String s;
    serializeJson(d, s);
    // one page at a time, timed: a send that waits on a slow page freezes the animation (stall report in main.cpp)
    static uint32_t slowLogAt = 0;
    for (uint8_t i = 0; i < WEBSOCKETS_SERVER_CLIENT_MAX; ++i) {
        if (!ws.clientIsConnected(i)) continue;
        const uint32_t t0 = micros();
        ws.sendTXT(i, s);
        const uint32_t us = micros() - t0;
        if (us > 50000 && millis() - slowLogAt > 10000) {
            slowLogAt = millis();
            elog::add("web: state to page %s took %u ms (%u bytes)", ws.remoteIP(i).toString().c_str(), unsigned(us / 1000), unsigned(s.length()));
        }
    }
    sentVer = app::version();
    lastPush = millis();
}

void sendPeers(int num) {
    JsonDocument d;
    peers::listJson(d, app::config().name);
    String s;
    serializeJson(d, s);
    if (num < 0) ws.broadcastTXT(s);
    else ws.sendTXT(uint8_t(num), s);
    sentPeers = peers::version();
}

// request from a phone on the setup hotspot (192.168.4.x)
bool viaAp(const IPAddress& ip) {
    const IPAddress a = wifi::apIp();
    return wifi::apActive() && ip[0] == a[0] && ip[1] == a[1] && ip[2] == a[2];
}
void noteSetup() { if (viaAp(server.client().remoteIP())) wifi::setupActivity(); }

void onWs(uint8_t num, WStype_t type, uint8_t* payload, size_t len) {
    if (type == WStype_CONNECTED) {
        JsonDocument d;
        app::stateJson(d);
        String s;
        serializeJson(d, s);
        ws.sendTXT(num, s);
        sendPeers(num);
        return;
    }
    if (type == WStype_BIN) { audio::feed(payload, len); return; }   // phone microphone, same packet as UDP
    if (type != WStype_TEXT || len > kMaxMsg) return;
    if (viaAp(ws.remoteIP(num))) wifi::setupActivity();
    JsonDocument d;
    if (deserializeJson(d, payload, len)) return;
    const char* t = d["t"] | "";
    if (!strcmp(t, "set")) app::set(d.as<JsonObjectConst>());
    else if (!strcmp(t, "next")) app::next();
    else if (!strcmp(t, "prev")) app::prev();
    else if (!strcmp(t, "calib")) app::calibrate(d["n"] | 0);
    else if (!strcmp(t, "test")) app::testColor(d["c"] | "");
    else if (!strcmp(t, "custom")) app::setCustom(d["slot"] | 0, d["c"].as<JsonArrayConst>());
}

// phones probe a known URL after joining a hotspot; any redirect makes them open the setup page
bool captive() {
    if (!wifi::apActive()) return false;
    const String host = server.hostHeader();
    if (host == wifi::apIp().toString()) return false;
    if (wifi::connected() && host == WiFi.localIP().toString()) return false;
    server.sendHeader(F("Location"), String(F("http://")) + wifi::apIp().toString() + '/', true);
    server.send(302, F("text/plain"), "");
    return true;
}

void handleRoot() {
    if (captive()) return;
    noteSetup();
#if FX_MINI
    server.send(200, F("text/plain"), F("Stepping-stone firmware: upload the full one at /update"));
    return;
#else
    if (server.header(F("If-None-Match")) == F(UI_ETAG)) { server.send(304); return; }
    server.sendHeader(F("Content-Encoding"), F("gzip"));
    server.sendHeader(F("ETag"), F(UI_ETAG));
    server.sendHeader(F("Cache-Control"), F("no-cache"));
    server.send_P(200, PSTR("text/html"), reinterpret_cast<PGM_P>(kUiGz), kUiGzLen);
#endif
}

#if FX_REVIEW_NAMES
// Review build only: GET /api/bench?fx=solid,hsolid&frames=200 draws each effect off-screen on 144 LEDs with its
// default palette and Effect value, 20 ms per frame, and returns microseconds per frame x 100. The LEDs pause meanwhile.
void handleBench() {
    const uint16_t n = 144;
    const uint16_t frames = server.hasArg(F("frames")) ? uint16_t(constrain(server.arg(F("frames")).toInt(), 1, 2000)) : 200;
    if (ESP.getFreeHeap() < 16000) { server.send(503, F("text/plain"), F("low memory")); return; }
    Rgb* px = new (std::nothrow) Rgb[n];
    uint8_t* arena = new (std::nothrow) uint8_t[FX_ARENA_BYTES];
    Palette* pal = new (std::nothrow) Palette();
    JsonDocument d;
    if (px && arena && pal) {
        String list = server.arg(F("fx"));
        char* save = nullptr;
        for (char* id = strtok_r(list.begin(), ",", &save); id; id = strtok_r(nullptr, ",", &save)) {
            const int fi = fx::find(id);
            if (fi < 0) continue;
            const EffectDef e = fx::def(uint8_t(fi));
            char pid[32];
            strncpy_P(pid, e.defPal, sizeof pid);
            pid[sizeof pid - 1] = 0;
            const int pi = pal::find(pid);
            pal->load(uint8_t(pi < 0 ? 0 : pi));
            Rng rng(99);
            Fx f;
            f.arena = arena;
            f.arenaSize = FX_ARENA_BYTES;
            f.rng = &rng;
            f.pal = pal;
            f.start(px, n);
            f.intensity = fx::mapIntensity(uint8_t(fi), e.defIntensity);
            uint32_t us = 0;
            for (uint16_t k = 0; k < frames; ++k) {
                f.dt = 20;
                f.now += 20;
                const uint32_t t0 = micros();
                f.beginFrame();
                e.fn(f);
                us += micros() - t0;
                ++f.call;
                if ((k & 15) == 15) yield();
            }
            d[id] = uint32_t((uint64_t(us) * 100) / frames);
        }
    }
    delete pal;
    delete[] arena;
    delete[] px;
    sendJson(d);
}
#endif

void handleMeta() {
    server.sendHeader(F("Access-Control-Allow-Origin"), F("*"));
    server.sendHeader(F("Cache-Control"), F("max-age=60"));
    if (!server.chunkedResponseModeStart(200, F("application/json"))) {
        server.send(505, F("text/plain"), F("HTTP/1.1 required"));
        return;
    }
    ChunkPrint out;
    app::streamMeta(out);
    out.flush();
    server.chunkedResponseFinalize();
}

}  // namespace

void begin() {
    server.collectHeaders(F("If-None-Match"));
    server.on(F("/"), HTTP_GET, handleRoot);
    server.on(F("/api/meta"), HTTP_GET, handleMeta);
#if FX_REVIEW_NAMES
    server.on(F("/api/bench"), HTTP_GET, handleBench);
#endif
    server.on(F("/api/wifi"), HTTP_GET, [] {
        noteSetup();
        JsonDocument d;
        wifi::infoJson(d);
        sendJson(d);
    });
    server.on(F("/api/wifi"), HTTP_POST, [] {
        JsonDocument d;
        const bool parsed = body(d);
        elog::add("setup: Wi-Fi form received from %s (%s): network \"%s\", name \"%s\"", server.client().remoteIP().toString().c_str(),
                  viaAp(server.client().remoteIP()) ? "hotspot" : "home network", d["ssid"] | "", d["name"] | "");
        // the name first, saved at once: saving the network restarts the garland 1.5 s later
        if (parsed && d["name"].is<const char*>() && *d["name"].as<const char*>()) {
            JsonDocument n;
            n["name"] = d["name"];
            app::set(n.as<JsonObjectConst>());
            app::flush();
        }
        if (!parsed || !wifi::save(d["ssid"], d["pass"] | "", d["hidden"] | false)) {
            JsonDocument e;
            e["ok"] = false;
            e["error"] = "bad network name or password";
            sendJson(e, 400);
            return;
        }
        sendOk();
    });
    server.on(F("/api/scan"), HTTP_GET, [] {
        noteSetup();
        JsonDocument d;
        wifi::scanJson(d);
        sendJson(d);
    });
    server.on(F("/api/retry"), HTTP_POST, [] { wifi::retry(); sendOk(); });
    server.on(F("/api/reboot"), HTTP_POST, [] { elog::add("reboot pressed"); sendOk(); rebootAt = millis() + 500; });
    server.on(F("/api/log"), HTTP_GET, [] {
        struct Chunks : Print {   // chunked reply: the log never sits in RAM whole
            size_t write(uint8_t c) override { return write(&c, 1); }
            size_t write(const uint8_t* b, size_t n) override { server.sendContent(reinterpret_cast<const char*>(b), n); return n; }
        } out;
        server.setContentLength(CONTENT_LENGTH_UNKNOWN);
        server.send(200, F("text/plain; charset=utf-8"), "");
        elog::dump(out);
        server.sendContent("");
    });
    server.on(F("/api/log"), HTTP_DELETE, [] { elog::clear(); sendOk(); });
    server.on(F("/api/factory"), HTTP_POST, [] {
        app::factoryReset();
        wifi::forget();
        sendOk();
        rebootAt = millis() + 500;
    });
    server.onNotFound([] {
        if (captive()) return;
        server.send(404, F("text/plain"), F("not found"));
    });
    updater.setup(&server, "/update");   // firmware .bin upload page
    server.begin();
    ws.begin();
    ws.onEvent(onWs);
    ws.enableHeartbeat(15000, 3000, 2);  // drop phones that went to sleep
}

void loop() {
    server.handleClient();
    ws.loop();
    const uint32_t now = millis();
    if ((app::version() != sentVer && now - lastPush >= kPushMinMs) || now - lastPush >= kPushIdleMs) broadcastState();
    if (peers::version() != sentPeers) sendPeers(-1);
    if (rebootAt && int32_t(now - rebootAt) >= 0) { app::flush(); elog::add("restart (page)"); ESP.restart(); }
}

}  // namespace web
