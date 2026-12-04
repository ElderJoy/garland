#include "sys/app.h"
#include "sys/elog.h"
#include "led/output.h"
#include "net/audio.h"
#include <LittleFS.h>

namespace app {
namespace {

constexpr char kCfgPath[] = "/cfg.json";
constexpr char kTmpPath[] = "/cfg.tmp";
constexpr uint32_t kSaveDelayMs = 5000;   // write flash only after changes settle
constexpr uint8_t kSingle = Scene::kCustomBase + Scene::kMaxCustom;
const char* const kOrders[] = {"GRB", "RGB", "BRG", "RBG", "GBR", "BGR"};

Rgb bufA[MAX_LEDS];
Rgb bufB[MAX_LEDS];
uint8_t arena[FX_ARENA_BYTES] __attribute__((aligned(4)));
Scene sc;
Config cfg;
uint32_t singleColor = 0xFF8000;
uint16_t calib = 0;
uint32_t testUntil = 0;              // the colour test ends by itself if the page goes away
constexpr uint32_t kTestMs = 120000;

uint32_t ver = 1;
uint32_t dirtyAt = 0;
bool dirty = false;
bool wiped = false;       // factory reset done: nothing may be saved before the restart
uint32_t saveUs = 0;      // time spent saving, for the stall report
char savedName[24] = "";
uint32_t lastFrame = 0;
uint32_t seenChanges = 0;
uint8_t histFx[2] = {0, 0}, histPal[2] = {0, 0};   // [0] = playing, [1] = before

// a scene picked by a person (Next / Prev) is saved; one picked by the rotation is not: a save is a flash write that
// freezes the animation for 100-300 ms (event log, 2026-11-25) and wears the flash
bool userScene = false;

void touch(bool persist = true) {
    ++ver;
    if (persist) { dirty = true; dirtyAt = millis(); }
}

// ---- small helpers ----
bool parseHex(const char* s, uint32_t& out) {
    if (!s) return false;
    if (*s == '#') ++s;
    if (strlen(s) != 6) return false;
    char* end;
    out = strtoul(s, &end, 16);
    return *end == 0;
}
void hex(char* buf, uint32_t c) { snprintf(buf, 7, "%06x", unsigned(c & 0xFFFFFF)); }

String fxId(uint8_t i) { return String(FPSTR(fx::def(i).id)); }
String palId(uint8_t i) {
    if (i == kSingle) return F("color");
    if (i >= Scene::kCustomBase) return String(F("custom")) + char('0' + i - Scene::kCustomBase);
    return String(FPSTR(pal::def(i).id));
}
int findPal(const char* id) {
    if (!id) return -1;
    if (!strcmp(id, "color")) return kSingle;
    if (!strncmp(id, "custom", 6) && id[6] >= '0' && id[6] < '0' + Scene::kMaxCustom && !id[7]) return Scene::kCustomBase + id[6] - '0';
    return pal::find(id);
}
const char* groupName(uint8_t g) {
    switch (g) {
    case G_XMAS: return "xmas";
    case G_WARM: return "warm";
    case G_COLD: return "cold";
    case G_GREEN: return "green";
    default: return "color";
    }
}

// rotation lists are saved as the ids switched OFF, so new effects/palettes start enabled
FxMask fxMaskFromOff(JsonArrayConst off) {
    FxMask m;
    for (JsonVariantConst v : off) { const int i = fx::find(v.as<const char*>()); if (i >= 0) m.clear(uint8_t(i)); }
    return m;
}
FxMask fxMaskFromOn(JsonArrayConst on) {
    FxMask m = FxMask::none();
    for (JsonVariantConst v : on) { const int i = fx::find(v.as<const char*>()); if (i >= 0) m.set(uint8_t(i)); }
    return m;
}
uint64_t palMaskFromOff(JsonArrayConst off) {
    uint64_t m = ~0ull;
    for (JsonVariantConst v : off) {
        const int i = findPal(v.as<const char*>());
        if (i >= 0 && i < 64) m &= ~(1ull << i);
        else if (i >= Scene::kCustomBase && i < kSingle) m &= ~(1ull << (60 + i - Scene::kCustomBase));
    }
    return m;
}
uint64_t palMaskFromOn(JsonArrayConst on) {
    uint64_t m = 0;
    for (JsonVariantConst v : on) {
        const int i = findPal(v.as<const char*>());
        if (i >= 0 && i < 60) m |= 1ull << i;   // bits 60..63 are the custom slots
        else if (i >= Scene::kCustomBase && i < kSingle) m |= 1ull << (60 + i - Scene::kCustomBase);
    }
    return m;
}
template <class F> void forEachPal(F f) {   // every palette the rotation mask can address
    for (uint8_t i = 0; i < pal::count(); ++i) f(i, i);
    for (uint8_t s = 0; s < Scene::kMaxCustom; ++s)
        if (sc.custom(s).n) f(uint8_t(Scene::kCustomBase + s), uint8_t(60 + s));
}

void applyOutput() {
    output::setOrder(ColorOrder(cfg.order));
    output::setPowerLimit(cfg.limitMa);
    output::setLeds(calib > cfg.leds ? calib : cfg.leds);
}

// ---- persistence ----
void save() {
    const uint32_t t0 = micros();
    JsonDocument d;
    d["name"] = cfg.name;
    d["leds"] = cfg.leds;
    d["order"] = cfg.order;
    d["limit"] = cfg.limitMa;
    d["bri"] = cfg.bri;
    d["on"] = sc.power();
    d["fx"] = fxId(sc.fxIndex());
    d["pal"] = palId(sc.palIndex());
    d["color"] = singleColor;
    d["speed"] = sc.speed();
    d["shuffle"] = sc.shuffle();
    d["glitter"] = sc.glitter();
    d["gd"] = sc.glitterDensity();
    d["rot"] = sc.rotation() == Scene::kRotateNever ? -1 : int32_t(sc.rotation());
    d["hold"] = sc.hold();
    JsonArray fxOff = d["fxOff"].to<JsonArray>();
    for (uint8_t i = 0; i < fx::count(); ++i)
        if (!sc.fxMask().has(i)) fxOff.add(fxId(i));
    JsonArray palOff = d["palOff"].to<JsonArray>();
    forEachPal([&](uint8_t i, uint8_t bit) { if (!((sc.palMask() >> bit) & 1)) palOff.add(palId(i)); });
    JsonObject ix = d["ix"].to<JsonObject>();
    for (uint8_t i = 0; i < fx::count(); ++i)
        if (sc.intensityOf(i) != fx::def(i).defIntensity) ix[fxId(i)] = sc.intensityOf(i);
    JsonArray cu = d["custom"].to<JsonArray>();
    for (uint8_t s = 0; s < Scene::kMaxCustom; ++s) {
        JsonArray a = cu.add<JsonArray>();
        for (uint8_t k = 0; k < sc.custom(s).n; ++k) a.add(sc.custom(s).c[k].code());
    }
    File f = LittleFS.open(kTmpPath, "w");
    if (!f) { elog::add("settings: cannot write %s", kTmpPath); return; }
    const size_t n = serializeJson(d, f);
    f.close();
    if (!LittleFS.rename(kTmpPath, kCfgPath)) elog::add("settings: rename to %s failed", kCfgPath);
    if (strcmp(cfg.name, savedName)) {   // log only what matters for setup, not every effect change
        elog::add("settings: saved, name \"%s\" (%u bytes)", cfg.name, unsigned(n));
        strlcpy(savedName, cfg.name, sizeof savedName);
    }
    dirty = false;
    saveUs += micros() - t0;
}

void load() {
    File f = LittleFS.open(kCfgPath, "r");
    if (!f) return;
    JsonDocument d;
    const DeserializationError err = deserializeJson(d, f);
    f.close();
    if (err) { Serial.printf_P(PSTR("[cfg] unreadable (%s), defaults\n"), err.c_str()); return; }
    strlcpy(cfg.name, d["name"] | "Garland", sizeof cfg.name);
    cfg.leds = constrain(d["leds"] | DEFAULT_LEDS, 1, MAX_LEDS);
    cfg.order = d["order"] | 0;
    if (cfg.order > 5) cfg.order = 0;
    cfg.limitMa = d["limit"] | 0;
    cfg.bri = d["bri"] | DEFAULT_BRIGHTNESS;
    singleColor = d["color"] | 0xFF8000u;
    for (uint8_t s = 0; s < Scene::kMaxCustom; ++s) {
        Scene::Custom c;
        for (JsonVariantConst v : d["custom"][s].as<JsonArrayConst>())
            if (c.n < Scene::kMaxColors) c.c[c.n++] = Rgb(v.as<uint32_t>());
        sc.setCustom(s, c);
    }
    for (JsonPairConst p : d["ix"].as<JsonObjectConst>()) {
        const int i = fx::find(p.key().c_str());
        if (i >= 0) sc.setIntensityOf(uint8_t(i), p.value().as<uint8_t>());
    }
    sc.setLists(fxMaskFromOff(d["fxOff"]), palMaskFromOff(d["palOff"]));
    sc.setSpeed(d["speed"] | DEFAULT_SPEED);
    sc.setShuffle(d["shuffle"] | false);
    sc.setGlitter(d["glitter"] | false, d["gd"] | 64);
    const int32_t rot = d["rot"] | 0;
    sc.setRotation(rot < 0 ? Scene::kRotateNever : uint32_t(rot));
    sc.setHold(d["hold"] | false);
    sc.setPower(d["on"] | true);
    const int f0 = fx::find(d["fx"] | "");
    const int p0 = findPal(d["pal"] | "");
    if (p0 == kSingle) sc.setSingleColor(Rgb(singleColor));
    if (f0 >= 0) sc.play(uint8_t(f0), p0 >= 0 && p0 != kSingle ? uint8_t(p0) : Scene::kNoPal);
    Serial.printf_P(PSTR("[cfg] loaded: %s, %u LEDs\n"), cfg.name, cfg.leds);
}

void logScene() {
    char name[32];
    fx::name(sc.fxIndex(), name, sizeof name);
    Serial.printf_P(PSTR("[scene] %s / %s\n"), name, palId(sc.palIndex()).c_str());
}

}  // namespace

const Config& config() { return cfg; }
Scene& scene() { return sc; }
uint8_t brightness() { return cfg.bri; }
uint32_t version() { return ver; }

void begin() {
    // LEDs first: a strip powered together with the ESP shows garbage until its first frame
    output::begin(DEFAULT_LEDS);
    sc.begin(bufA, bufB, arena, sizeof arena, MAX_LEDS, RANDOM_REG32);
    sc.setAudio(&audio::frame());
    sc.setSpeed(DEFAULT_SPEED);
    if (!LittleFS.begin()) Serial.println(F("[fs] mount failed"));
    load();
    strlcpy(savedName, cfg.name, sizeof savedName);
    sc.setLeds(cfg.leds);
    applyOutput();
    if (sc.changes() <= 2) sc.next();   // nothing saved: start with a random scene
    histFx[0] = histFx[1] = sc.fxIndex();
    histPal[0] = histPal[1] = sc.palIndex();
    seenChanges = sc.changes();
    logScene();
}

void loop() {
    const uint32_t now = millis();
    if (dirty && !wiped && now - dirtyAt >= kSaveDelayMs) save();
    if (testUntil && int32_t(now - testUntil) >= 0) { testUntil = 0; sc.test(false); touch(false); }
    static bool hearing = false;   // sender appeared / went away: the page shows it
    if (audio::active() != hearing) { hearing = audio::active(); touch(false); }
    if (now - lastFrame < 1000 / FPS_MAX) return;
    lastFrame = now;
    static uint8_t shownBri = 0;   // an unchanged picture at the same brightness is not converted or sent again
    if (sc.render(now) || cfg.bri != shownBri || output::stale()) {
        output::show(sc, cfg.bri);
        shownBri = cfg.bri;
    }
    if (sc.changes() != seenChanges) {   // a new scene (rotation or command)
        seenChanges = sc.changes();
        if (sc.fxIndex() != histFx[0] || sc.palIndex() != histPal[0]) {
            histFx[1] = histFx[0]; histPal[1] = histPal[0];
            histFx[0] = sc.fxIndex(); histPal[0] = sc.palIndex();
        }
        touch(userScene);
        userScene = false;
        logScene();
    }
}

void set(JsonObjectConst in) {
    bool out = false;
    if (in["on"].is<bool>()) sc.setPower(in["on"]);
    if (in["bri"].is<int>()) cfg.bri = constrain(in["bri"].as<int>(), 1, 255);
    if (in["speed"].is<int>()) sc.setSpeed(constrain(in["speed"].as<int>(), 0, 255));
    if (in["ix"].is<int>()) sc.setIntensity(constrain(in["ix"].as<int>(), 0, 255));
    if (in["shuffle"].is<bool>()) sc.setShuffle(in["shuffle"]);
    if (in["glitter"].is<bool>() || in["gd"].is<int>())
        sc.setGlitter(in["glitter"] | sc.glitter(), constrain(in["gd"] | sc.glitterDensity(), 1, 255));
    if (in["hold"].is<bool>()) sc.setHold(in["hold"]);
    if (in["rot"].is<int>()) {
        const int32_t r = in["rot"];
        sc.setRotation(r < 0 ? Scene::kRotateNever : uint32_t(r < 5000 && r != 0 ? 5000 : r));
    }
    if (in["fxOn"].is<JsonArrayConst>()) sc.setLists(fxMaskFromOn(in["fxOn"]), sc.palMask());
    if (in["palOn"].is<JsonArrayConst>()) sc.setLists(sc.fxMask(), palMaskFromOn(in["palOn"]));
    if (in["color"].is<const char*>()) {
        uint32_t c;
        if (parseHex(in["color"], c)) { singleColor = c; sc.setSingleColor(Rgb(c)); }
    }
    if (in["pal"].is<const char*>()) {
        const int p = findPal(in["pal"]);
        if (p == kSingle) sc.setSingleColor(Rgb(singleColor));
        else if (p >= 0) sc.setPalette(uint8_t(p));
    }
    if (in["fx"].is<const char*>()) {
        const int f = fx::find(in["fx"]);
        if (f >= 0) sc.play(uint8_t(f));
    }
    if (in["name"].is<const char*>()) {
        const char* n = in["name"];
        if (*n) strlcpy(cfg.name, n, sizeof cfg.name);
    }
    if (in["leds"].is<int>()) {
        cfg.leds = constrain(in["leds"].as<int>(), 1, MAX_LEDS);
        sc.setLeds(cfg.leds);
        out = true;
    }
    if (in["order"].is<const char*>()) {
        for (uint8_t i = 0; i < 6; ++i)
            if (!strcmp(in["order"], kOrders[i])) cfg.order = i;
        out = true;
    }
    if (in["limit"].is<int>()) { cfg.limitMa = constrain(in["limit"].as<int>(), 0, 20000); out = true; }
    if (out) applyOutput();
    touch();
}

void next() { userScene = true; sc.next(); }

void prev() {
    userScene = true;
    sc.play(histFx[1], fx::ownPalette(histFx[1]) ? Scene::kNoPal : histPal[1]);
}

void calibrate(uint16_t n) {
    calib = n > MAX_LEDS ? MAX_LEDS : n;
    sc.calibrate(calib);
    applyOutput();
    touch(false);
}

void testColor(const char* h) {
    uint32_t c;
    if (h && parseHex(h, c)) {
        sc.setPower(true);
        sc.test(true, Rgb(c));
        testUntil = millis() + kTestMs;
        if (!testUntil) testUntil = 1;
    } else {
        sc.test(false);
        testUntil = 0;
    }
    touch(false);
}

void setCustom(uint8_t slot, JsonArrayConst colors) {
    if (slot >= Scene::kMaxCustom) return;
    Scene::Custom c;
    for (JsonVariantConst v : colors) {
        uint32_t rgb;
        if (c.n < Scene::kMaxColors && parseHex(v.as<const char*>(), rgb)) c.c[c.n++] = Rgb(rgb);
    }
    sc.setCustom(slot, c);
    touch();
}

uint32_t takeSaveUs() {
    const uint32_t v = saveUs;
    saveUs = 0;
    return v;
}

void flush() {
    if (dirty && !wiped) save();
}

void factoryReset() {
    elog::add("factory reset: settings and Wi-Fi erased");
    wiped = true;
    LittleFS.remove(kCfgPath);
    LittleFS.remove(F("/wifi.json"));
    dirty = false;
}

void stateJson(JsonDocument& d) {
    d["t"] = "state";
    d["on"] = sc.power();
    d["audio"] = audio::active();
    d["bri"] = cfg.bri;
    d["fx"] = fxId(sc.fxIndex());
    d["pal"] = palId(sc.palIndex());
    char h[8];
    hex(h, singleColor);
    d["color"] = h;
    d["speed"] = sc.liveSpeed();
    d["ix"] = sc.liveIntensity();
    d["shuffle"] = sc.shuffle();
    d["glitter"] = sc.glitter();
    d["gd"] = sc.glitterDensity();
    d["rot"] = sc.rotation() == Scene::kRotateNever ? -1 : int32_t(sc.rotation());
    d["hold"] = sc.hold();
    const uint32_t left = sc.msToNext(millis());
    d["next"] = left == Scene::kRotateNever ? -1 : int32_t(left);
    d["leds"] = cfg.leds;
    d["order"] = kOrders[cfg.order];
    d["limit"] = cfg.limitMa;
    d["name"] = cfg.name;
    d["ver"] = FW_VERSION;
    d["mA"] = output::stats().milliamps;
    d["calib"] = calib;
    JsonArray fxOn = d["fxOn"].to<JsonArray>();
    for (uint8_t i = 0; i < fx::count(); ++i)
        if (sc.fxMask().has(i)) fxOn.add(fxId(i));
    JsonArray palOn = d["palOn"].to<JsonArray>();
    forEachPal([&](uint8_t i, uint8_t bit) { if ((sc.palMask() >> bit) & 1) palOn.add(palId(i)); });
    JsonArray cu = d["custom"].to<JsonArray>();
    for (uint8_t s = 0; s < Scene::kMaxCustom; ++s) {
        JsonArray a = cu.add<JsonArray>();
        for (uint8_t k = 0; k < sc.custom(s).n; ++k) { hex(h, sc.custom(s).c[k].code()); a.add(h); }
    }
}

// written piece by piece: the whole list is ~9 KB, too big to build in RAM at once
void streamMeta(Print& out) {
    char buf[48];
    out.print(F("{\"fx\":["));
    for (uint8_t i = 0; i < fx::count(); ++i) {
        if (i) out.print(',');
        out.print(F("{\"id\":\""));
        out.print(FPSTR(fx::def(i).id));
        fx::name(i, buf, sizeof buf);
        out.print(F("\",\"name\":\""));
        out.print(buf);
        out.print(F("\",\"ix\":\""));
        const char* at = fx::def(i).meta;
        while (pgm_read_byte(at) && pgm_read_byte(at) != '@') ++at;
        if (pgm_read_byte(at)) {
            size_t k = 0;
            for (const char* p = at + 1; k + 1 < sizeof buf; ++p) {
                const char c = char(pgm_read_byte(p));
                if (!c || c == ';') break;
                buf[k++] = c;
            }
            buf[k] = 0;
            out.print(buf);
        }
        out.print(F("\",\"tags\":\""));
        {   // the part after the second ';'
            const char* p = fx::def(i).meta;
            for (uint8_t semis = 0; pgm_read_byte(p) && semis < 2; ++p)
                if (pgm_read_byte(p) == ';') ++semis;
            out.print(FPSTR(p));
        }
        out.print(F("\",\"dix\":"));
        out.print(fx::def(i).defIntensity);
        out.print(F(",\"own\":"));
        out.print(fx::ownPalette(i) ? F("true}") : F("false}"));
    }
    out.print(F("],\"pal\":["));
    Palette p;   // ~830 B on the stack, one at a time
    for (uint8_t i = 0; i < pal::count(); ++i) {
        const PaletteDef d = pal::def(i);
        p.load(i);
        if (i) out.print(',');
        out.print(F("{\"id\":\""));
        out.print(FPSTR(d.id));
        out.print(F("\",\"name\":\""));
        out.print(FPSTR(d.name));
        out.print(F("\",\"group\":\""));
        out.print(groupName(d.group));
        out.print(F("\",\"c\":["));
        for (uint8_t k = 0; k < 16; ++k) {
            hex(buf, p.at(uint8_t(k * 17)).code());
            out.print(k ? F(",\"") : F("\""));
            out.print(buf);
            out.print('"');
        }
        out.print(F("]}"));
        yield();
    }
    out.print(F("],\"groups\":[\"xmas\",\"warm\",\"cold\",\"green\",\"color\"],"));
#ifdef PAL_COMPARE
    out.print(F("\"pairs\":true,"));   // palettes come in orig/mine pairs: the page shows two per row
#endif
    out.print(F("\"maxLeds\":"));
    out.print(MAX_LEDS);
    out.print('}');
}

}  // namespace app
