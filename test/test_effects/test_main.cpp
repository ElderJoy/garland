// Host tests: every effect on many LED counts and palettes, under AddressSanitizer.
//   pio test -e native
#include <unity.h>
#include <vector>
#include <stdio.h>

#include "fx/fx.h"
#include "scene/scene.h"
#include "fx/audio.h"

static const uint16_t kCounts[] = {1, 2, 3, 17, 60, 255, 256, 300, MAX_LEDS};
static const uint32_t kFrames = 1500;   // 30 s at 50 fps

struct RunResult { bool lit; uint32_t hash; size_t peak; };

static RunResult runEffect(uint8_t e, uint8_t palIdx, uint16_t n, uint32_t seed, uint8_t ix, uint16_t dtMs = 20) {
    std::vector<Rgb> px(n);                       // exact size: ASan flags any write past n
    std::vector<uint8_t> arena(FX_ARENA_BYTES);
    Palette pal;
    pal.load(palIdx);
    Rng rng(seed);
    Fx fx;
    fx.arena = arena.data();
    fx.arenaSize = arena.size();
    fx.rng = &rng;
    fx.pal = &pal;
    fx.start(px.data(), n);
    fx.intensity = ix;
    const EffectFn fn = fx::def(e).fn;
    RunResult r{false, 2166136261u, 0};
    for (uint32_t f = 0; f < kFrames; ++f) {
        fx.dt = dtMs;
        fx.now += dtMs;
        fx.beginFrame();
        fn(fx);
        ++fx.call;
        for (uint16_t i = 0; i < n; ++i) {
            if (!px[i].isBlack()) r.lit = true;
            r.hash = (r.hash ^ px[i].code()) * 16777619u;
        }
    }
    r.peak = fx.arenaPeak;
    return r;
}

static void name(uint8_t e, char* buf) { fx::name(e, buf, 40); }

// ---- sound: WLED Audio Sync parser and the sound effects with fake audio ----
static void packet(uint8_t* p, float raw, float smth, uint8_t peak, uint8_t band, float hz) {
    memset(p, 0, audio::kPacketV2);
    memcpy(p, "00002", 6);
    memcpy(p + 8, &raw, 4);
    memcpy(p + 12, &smth, 4);
    p[16] = peak;
    for (uint8_t b = 0; b < 16; ++b) p[18 + b] = uint8_t(band + b * 7);
    memcpy(p + 40, &hz, 4);
}

void test_audio_parse() {
    uint8_t p[96];
    AudioFrame f;
    packet(p, 300.0f, 120.5f, 1, 10, 440.0f);
    TEST_ASSERT_TRUE(audio::parse(p, audio::kPacketV2, f));
    TEST_ASSERT_EQUAL_UINT8(255, f.volRaw);   // clamped
    TEST_ASSERT_EQUAL_UINT8(120, f.vol);
    TEST_ASSERT_TRUE(f.peak);
    TEST_ASSERT_EQUAL_UINT8(10, f.bands[0]);
    TEST_ASSERT_EQUAL_UINT8(115, f.bands[15]);
    TEST_ASSERT_EQUAL_UINT16(440, f.peakHz);
    TEST_ASSERT_EQUAL_UINT32(1, f.seq);
    TEST_ASSERT_FALSE(audio::parse(p, 43, f));                 // short
    TEST_ASSERT_FALSE(audio::parse(p, 88, f));                 // v1 size / junk
    TEST_ASSERT_FALSE(audio::parse(nullptr, audio::kPacketV2, f));
    p[4] = '1';
    TEST_ASSERT_FALSE(audio::parse(p, audio::kPacketV2, f));   // v1 header
    TEST_ASSERT_EQUAL_UINT32(1, f.seq);                        // rejected packets change nothing
    TEST_ASSERT_EQUAL_UINT8(120, f.vol);
    packet(p, __builtin_nanf(""), -5.0f, 0, 0, __builtin_nanf(""));
    TEST_ASSERT_TRUE(audio::parse(p, audio::kPacketV2, f));
    TEST_ASSERT_EQUAL_UINT8(0, f.volRaw);
    TEST_ASSERT_EQUAL_UINT8(0, f.vol);
    TEST_ASSERT_EQUAL_UINT16(0, f.peakHz);
}

// every sound effect at every LED count with changing fake audio, sender dropouts included (ASan
// catches out-of-range writes); without audio the generic all-effects test runs them with fx.audio null
void test_sound_effects_with_audio() {
    const char* ids[] = {"vumeter", "spectrum", "beatripple", "basssparkle"};
    for (const char* id : ids) {
        const int e = fx::find(id);
        TEST_ASSERT_TRUE_MESSAGE(e >= 0, id);
        for (uint16_t n : kCounts) {
            std::vector<Rgb> px(n);
            std::vector<uint8_t> arena(FX_ARENA_BYTES);
            Palette pal;
            pal.load(0);
            Rng rng(5);
            AudioFrame a;
            Fx fx;
            fx.arena = arena.data();
            fx.arenaSize = arena.size();
            fx.rng = &rng;
            fx.pal = &pal;
            fx.audio = &a;
            fx.start(px.data(), n);
            bool lit = false;
            uint32_t changes = 0, prev = 0;
            for (uint32_t f = 0; f < kFrames; ++f) {
                a.active = (f / 300) % 3 != 2;
                a.vol = uint8_t((f * 7) & 0xFF);
                a.volRaw = uint8_t(255 - a.vol);
                a.peak = f % 25 == 0;
                for (uint8_t b = 0; b < 16; ++b) a.bands[b] = uint8_t(f * (b + 1));
                ++a.seq;
                fx.intensity = uint8_t(f / 6);
                fx.dt = 20;
                fx.now += 20;
                fx.beginFrame();
                fx::def(uint8_t(e)).fn(fx);
                ++fx.call;
                uint32_t h = 2166136261u;
                for (uint16_t i = 0; i < n; ++i) {
                    lit |= !px[i].isBlack();
                    h = (h ^ px[i].code()) * 16777619u;
                }
                changes += h != prev;
                prev = h;
            }
            TEST_ASSERT_TRUE_MESSAGE(lit, id);
            TEST_ASSERT_TRUE_MESSAGE(changes > kFrames / 4, id);   // it reacts, not a still picture
            TEST_ASSERT_TRUE_MESSAGE(fx.arenaPeak <= FX_ARENA_BYTES, id);
        }
    }
}

void test_registry_ids_unique() {
    for (uint8_t a = 0; a < fx::count(); ++a)
        for (uint8_t b = a + 1; b < fx::count(); ++b) {
            char m[80];
            snprintf(m, sizeof m, "duplicate effect id at %u and %u", a, b);
            TEST_ASSERT_MESSAGE(strcmp(fx::def(a).id, fx::def(b).id) != 0, m);
        }
    for (uint8_t a = 0; a < pal::count(); ++a)
        for (uint8_t b = a + 1; b < pal::count(); ++b)
            TEST_ASSERT_MESSAGE(strcmp(pal::def(a).id, pal::def(b).id) != 0, "duplicate palette id");
}

// every effect carries "<level 1-5><look>" as its first tag (the page relies on it)
void test_tags() {
    static const char* looks[] = {"st", "wv", "tw", "mv", "fi", "bu", "so"};
    for (uint8_t e = 0; e < fx::count(); ++e) {
        const char* p = fx::def(e).meta;
        uint8_t semis = 0;
        for (; *p && semis < 2; ++p) if (*p == ';') ++semis;
        char m[64];
        fx::name(e, m, sizeof m);
        TEST_ASSERT_MESSAGE(semis == 2 && p[0] >= '1' && p[0] <= '5', m);
        bool ok = false;
        for (const char* l : looks) ok |= p[1] == l[0] && p[2] == l[1] && (p[3] == ' ' || !p[3]);
        TEST_ASSERT_MESSAGE(ok, m);
    }
}

void test_default_palettes_exist() {
    for (uint8_t e = 0; e < fx::count(); ++e) {
        char m[80], nm[40];
        name(e, nm);
        snprintf(m, sizeof m, "%s: unknown default palette '%s'", nm, fx::def(e).defPal);
        TEST_ASSERT_MESSAGE(pal::find(fx::def(e).defPal) >= 0, m);
    }
}

// bounds (ASan), arena limits, something lit, all LED counts
void test_all_effects_all_counts() {
    const int rgw = pal::find("rgb");
    for (uint8_t e = 0; e < fx::count(); ++e) {
        char nm[40];
        name(e, nm);
        for (uint16_t n : kCounts) {
            const RunResult r = runEffect(e, uint8_t(rgw), n, 1234 + n, fx::def(e).defIntensity);
            char m[120];
            snprintf(m, sizeof m, "%s @ %u LEDs: arena peak %zu > %d", nm, n, r.peak, FX_ARENA_BYTES);
            TEST_ASSERT_MESSAGE(r.peak <= FX_ARENA_BYTES, m);
            snprintf(m, sizeof m, "%s @ %u LEDs: nothing lit in %u frames", nm, n, kFrames);
            TEST_ASSERT_MESSAGE(r.lit, m);
        }
    }
}

// extreme sliders and frame rates, every palette (one LED count)
void test_all_effects_extremes() {
    for (uint8_t e = 0; e < fx::count(); ++e)
        for (uint8_t p = 0; p < pal::count(); ++p) {
            runEffect(e, p, 77, 99, 0, 5);
            runEffect(e, p, 77, 99, 255, 100);
        }
    TEST_PASS();
}

void test_deterministic() {
    for (uint8_t e = 0; e < fx::count(); ++e) {
        const RunResult a = runEffect(e, 0, 120, 42, 128);
        const RunResult b = runEffect(e, 0, 120, 42, 128);
        char nm[40], m[80];
        name(e, nm);
        snprintf(m, sizeof m, "%s is not deterministic for a fixed seed", nm);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(a.hash, b.hash, m);
    }
}

// ---- palettes ----
void test_palette_list_matches_espurna() {
    // RGB is three solid thirds since 0.3.0: red, green, blue with no blends between them
    Palette p;
    p.load(uint8_t(pal::find("rgb")));
    TEST_ASSERT_EQUAL_HEX32(0xFF0000, p.at(0).code());
    TEST_ASSERT_EQUAL_HEX32(0x00FF00, p.at(128).code());
    TEST_ASSERT_EQUAL_HEX32(0x0000FF, p.at(220).code());
    TEST_ASSERT_EQUAL_UINT8(3, p.cleanCount());
}

void test_palette_gradient_edges() {
    Palette p;
    p.load(uint8_t(pal::find("jul")));
    TEST_ASSERT_FALSE(p.at(0).isBlack());
    TEST_ASSERT_FALSE(p.at(255).isBlack());
}

void test_single_colour_contrast_not_black() {
    Palette p;
    p.single(Rgb(0x00FF00));
    Rng r(1);
    TEST_ASSERT_EQUAL_HEX32(0x00FF00, p.contrast(Rgb(0x00FF00), r).code());
}

// ---- scene ----
static std::vector<Rgb> A(MAX_LEDS), B(MAX_LEDS);
static std::vector<uint8_t> arena(FX_ARENA_BYTES);

void test_scene_rotation_never_repeats() {
    Scene s;
    s.begin(A.data(), B.data(), arena.data(), arena.size(), MAX_LEDS, 7);
    s.setLeds(50);
    s.setRotation(1000);
    uint8_t prev = s.fxIndex();
    uint32_t t = 1;
    int changes = 0;
    for (int f = 0; f < 50 * 60; ++f, t += 20) {
        s.render(t);
        if (s.fxIndex() != prev) { ++changes; prev = s.fxIndex(); }
    }
    TEST_ASSERT_TRUE(changes >= 45);   // ~60 periods; an effect that is mid-cycle may hold its scene longer (ROTATE_BUSY_MAX_MS)
}

// switched off: no scene change and the effect stands still; on again: a full period before the next change
void test_scene_off_pauses() {
    Scene s;
    s.begin(A.data(), B.data(), arena.data(), arena.size(), MAX_LEDS, 7);
    s.setLeds(50);
    s.setRotation(1000);
    uint32_t t = 1;
    for (int f = 0; f < 10; ++f, t += 20) s.render(t);
    s.setPower(false);
    for (int f = 0; f < 50; ++f, t += 20) s.render(t);   // 1 s: fade out done
    const uint8_t fx0 = s.fxIndex();
    const uint32_t c0 = s.changes();
    for (int f = 0; f < 50 * 30; ++f, t += 20) s.render(t);   // 30 s off
    TEST_ASSERT_EQUAL_UINT8(fx0, s.fxIndex());
    TEST_ASSERT_EQUAL_UINT32(c0, s.changes());
    s.setPower(true);
    for (int f = 0; f < 40; ++f, t += 20) s.render(t);   // 0.8 s on: not yet
    TEST_ASSERT_EQUAL_UINT8(fx0, s.fxIndex());
    for (int f = 0; f < 50 * 3; ++f, t += 20) s.render(t);
    TEST_ASSERT_TRUE(s.fxIndex() != fx0);
}

// An effect whose frame cannot change says so (fx.still), and only then.
static bool stillAfter(const char* id, uint32_t frames) {
    std::vector<Rgb> px(300);
    Palette pal;
    pal.load(0);
    Rng rng(5);
    Fx fx;
    fx.arena = arena.data();
    fx.arenaSize = arena.size();
    fx.rng = &rng;
    fx.pal = &pal;
    fx.start(px.data(), 300);
    const int e = fx::find(id);
    TEST_ASSERT_TRUE_MESSAGE(e >= 0, id);
    fx.intensity = fx::def(uint8_t(e)).defIntensity;
    for (uint32_t f = 0; f < frames; ++f) { fx.dt = 20; fx.now += 20; fx.beginFrame(); fx::def(uint8_t(e)).fn(fx); ++fx.call; }
    return fx.still;
}

void test_still_flag() {
    TEST_ASSERT_TRUE(stillAfter("stillgrad", 1));
    TEST_ASSERT_TRUE(stillAfter("bulbs", 1));
    const char* moving[] = {"ember", "tide", "storm", "meteors", "blossom", "evening", "weather", "gradient", "hsolid"};
    for (const char* id : moving) TEST_ASSERT_FALSE_MESSAGE(stillAfter(id, 50), id);
}

// A still effect is drawn once: the scene then reports an unchanged picture until intensity, glitter or palette change it.
void test_scene_still_skips() {
    Scene s;
    s.begin(A.data(), B.data(), arena.data(), arena.size(), MAX_LEDS, 7);
    s.setLeds(100);
    s.setRotation(3600000);
    s.play(uint8_t(fx::find("stillgrad")));
    uint32_t t = 1;
    for (int f = 0; f < 50 * 5; ++f, t += 20) s.render(t);   // past the cross-fade
    TEST_ASSERT_FALSE(s.render(t += 20));
    TEST_ASSERT_FALSE(s.render(t += 20));
    s.setIntensity(30);
    TEST_ASSERT_TRUE(s.render(t += 20));
    TEST_ASSERT_FALSE(s.render(t += 20));
    s.setGlitter(true, 80);
    TEST_ASSERT_TRUE(s.render(t += 20));
    s.setGlitter(false);
    s.play(uint8_t(fx::find("storm")));
    for (int f = 0; f < 50 * 5; ++f, t += 20) s.render(t);
    TEST_ASSERT_TRUE(s.render(t += 20));
}

// Events: a layer that shows only now and then draws new random numbers per event, so two seeds differ.
// Suites: the picture after the first act (sum of all channels) differs from the first act's.
static uint32_t sumAt(const char* id, uint32_t sec0, uint32_t sec1, uint32_t* first) {
    std::vector<Rgb> px(144);
    Palette pal;
    pal.load(0);
    Rng rng(9);
    Fx fx;
    fx.arena = arena.data();
    fx.arenaSize = arena.size();
    fx.rng = &rng;
    fx.pal = &pal;
    fx.start(px.data(), 144);
    const EffectDef d = fx::def(uint8_t(fx::find(id)));
    fx.intensity = d.defIntensity;
    uint32_t sum = 0;
    for (uint32_t f = 0; f < sec1 * 50; ++f) {
        fx.dt = 20; fx.now += 20; fx.beginFrame(); d.fn(fx); ++fx.call;
        if (f + 1 == sec0 * 50 || f + 1 == sec1 * 50) {
            sum = 0;
            for (const Rgb& c : px) sum += c.r + c.g * 3u + c.b * 7u;
            if (f + 1 == sec0 * 50) *first = sum;
        }
    }
    return sum;
}

void test_events_and_suites_change() {
    const char* events[] = {"storm", "meteors", "fireflies", "gusts", "sunbreak", "raindrops", "blossom"};
    for (const char* id : events) {
        const int e = fx::find(id);
        TEST_ASSERT_TRUE_MESSAGE(e >= 0, id);
        const RunResult a = runEffect(uint8_t(e), 0, 144, 3, 128);
        const RunResult b = runEffect(uint8_t(e), 0, 144, 4, 128);
        TEST_ASSERT_TRUE_MESSAGE(a.lit, id);
        TEST_ASSERT_TRUE_MESSAGE(a.hash != b.hash, id);
    }
    struct { const char* id; uint32_t sec0, sec1; } suites[] = {{"evening", 30, 110}, {"weather", 30, 95}, {"medley", 60, 220}};
    for (const auto& su : suites) {
        TEST_ASSERT_TRUE_MESSAGE(fx::find(su.id) >= 0, su.id);
        uint32_t a = 0;
        const uint32_t b = sumAt(su.id, su.sec0, su.sec1, &a);
        TEST_ASSERT_TRUE_MESSAGE(a != b && a && b, su.id);
    }
}

void test_scene_calibration_pattern() {
    Scene s;
    s.begin(A.data(), B.data(), arena.data(), arena.size(), MAX_LEDS, 7);
    s.calibrate(123);
    s.render(10);
    TEST_ASSERT_EQUAL_UINT16(123, s.leds());
    TEST_ASSERT_EQUAL_HEX32(0xFF0000, s.pixel(122).code());
    TEST_ASSERT_FALSE(s.pixel(0).isBlack());
    s.calibrate(0);
}

void test_scene_speed_curve() {
    Scene s;
    s.begin(A.data(), B.data(), arena.data(), arena.size(), MAX_LEDS, 7);
    s.setSpeed(128);   // ~1x: no crash, effect clock advances
    for (uint32_t t = 1; t < 2000; t += 20) s.render(t);
    TEST_PASS();
}

// every effect has a range line, and each range is a real range
void test_tune_every_effect() {
    for (uint8_t e = 0; e < fx::count(); ++e) {
        char m[64];
        snprintf(m, sizeof m, "%s has no TUNE line or an empty range", fx::def(e).id);
        const EffectTune t = fx::tune(e);
        TEST_ASSERT_TRUE_MESSAGE(fx::hasTune(e) && t.sLo < t.sHi && t.iLo < t.iHi, m);
    }
}

// the effect sees the slider mapped onto its range; the UI keeps the slider value
void test_scene_maps_sliders() {
    Scene s;
    s.begin(A.data(), B.data(), arena.data(), arena.size(), MAX_LEDS, 7);
    const int fw = fx::find("larson");   // Effect 50..85 %
    const int ds = fx::find("dancingshadows");   // speed 0..18 %
    TEST_ASSERT_TRUE(fw >= 0 && ds >= 0);
    s.play(uint8_t(fw));
    s.setIntensity(0);
    TEST_ASSERT_EQUAL_UINT8(0, s.liveIntensity());
    TEST_ASSERT_EQUAL_UINT8(128, s.effectIntensity());
    s.setIntensity(255);
    TEST_ASSERT_EQUAL_UINT8(217, s.effectIntensity());
    s.setSpeed(255);
    s.play(uint8_t(ds));
    TEST_ASSERT_EQUAL_UINT8(255, s.liveSpeed());
    TEST_ASSERT_EQUAL_UINT8(46, s.effectSpeed());
    s.setSpeed(0);
    TEST_ASSERT_EQUAL_UINT8(0, s.effectSpeed());
}

// shuffle: new effects get random 10 %-step values, the saved ones stay and come back when off
void test_scene_shuffle_keeps_saved_values() {
    Scene s;
    s.begin(A.data(), B.data(), arena.data(), arena.size(), MAX_LEDS, 7);
    s.setLeds(50);
    s.setSpeed(200);
    s.play(1);
    s.setIntensity(33);
    s.setShuffle(true);
    bool differs = false;
    for (int k = 0; k < 20; ++k) {
        s.next();
        const uint8_t sp = s.liveSpeed(), ix = s.liveIntensity();
        TEST_ASSERT_TRUE(sp >= 51 && sp <= 204);
        TEST_ASSERT_TRUE(ix >= 51 && ix <= 229);
        if (sp != 200) differs = true;
        s.setPalette(s.palIndex());   // a palette change keeps the random values
        TEST_ASSERT_EQUAL_UINT8(sp, s.liveSpeed());
        TEST_ASSERT_EQUAL_UINT8(ix, s.liveIntensity());
    }
    TEST_ASSERT_TRUE(differs);
    TEST_ASSERT_EQUAL_UINT8(200, s.speed());
    s.play(1);
    s.setShuffle(false);
    TEST_ASSERT_EQUAL_UINT8(200, s.liveSpeed());
    TEST_ASSERT_EQUAL_UINT8(33, s.liveIntensity());
    s.next();
    TEST_ASSERT_EQUAL_UINT8(200, s.liveSpeed());
    TEST_ASSERT_EQUAL_UINT8(s.intensityOf(s.fxIndex()), s.liveIntensity());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_registry_ids_unique);
    RUN_TEST(test_default_palettes_exist);
    RUN_TEST(test_tags);
    RUN_TEST(test_audio_parse);
    RUN_TEST(test_sound_effects_with_audio);
    RUN_TEST(test_palette_list_matches_espurna);
    RUN_TEST(test_palette_gradient_edges);
    RUN_TEST(test_single_colour_contrast_not_black);
    RUN_TEST(test_all_effects_all_counts);
    RUN_TEST(test_all_effects_extremes);
    RUN_TEST(test_deterministic);
    RUN_TEST(test_scene_rotation_never_repeats);
    RUN_TEST(test_scene_off_pauses);
    RUN_TEST(test_scene_calibration_pattern);
    RUN_TEST(test_scene_speed_curve);
    RUN_TEST(test_scene_shuffle_keeps_saved_values);
    RUN_TEST(test_tune_every_effect);
    RUN_TEST(test_scene_maps_sliders);
    RUN_TEST(test_still_flag);
    RUN_TEST(test_scene_still_skips);
    RUN_TEST(test_events_and_suites_change);
    return UNITY_END();
}
