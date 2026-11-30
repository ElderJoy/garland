// Sweeps every effect over a grid of speed × intensity and measures how it looks (not a test).
//   g++ -std=gnu++17 -O2 -DGARLAND_NATIVE -Isrc tools/fx_sweep.cpp src/fx/*.cpp src/fx/effects/*.cpp src/pal/*.cpp -o fx_sweep
//   (tools/fx_sweep.py does this and turns the output into a picture report)
//   ./fx_sweep OUT_DIR [fx_id,...|all] [mapped] [music] [long]   → OUT_DIR/metrics.jsonl and OUT_DIR/<id>.rgb
// "music": a synthetic 120 bpm song feeds fx.audio (kick on the beat, swaying mids and treble);
// "long": 60 s measured instead of 12 s (for effects with rare events, e.g. Sleepy Face).
// "mapped": the grid is page-slider %, mapped onto each effect's range (effects_tune.def) as the scene does;
// without it the grid is the raw value the effect sees.
// Same clock as the scene: 50 fps, the effect clock scaled by 64·2^(4·speed/255)/256 (0.25x … 4x).
// 100 LEDs (the default garland), effect default palette, 3 s warm-up, then 12 s measured.
// One JSON line per (effect, speed %, intensity %):
//   lit    share of LED-frames visibly on (sum > 40 of 765)          bri   mean brightness, % of full white
//   move   mean colour change per LED per frame, % of 765            jump  share of LED-frames changing > 96 at once
//   edge   mean colour step between neighbours, % of 765             blank share of frames with < 2 % of LEDs on
//   strobe share of frames whose mean brightness jumps > 6 %         still share of frames identical to the previous
//   peaks  brightness swings (> 45 of 765) per LED per second — the tempo of twinkles / waves
//   hues   12 hue buckets that hold ≥ 3 % of the coloured lit LED-frames
// The .rgb file holds, for each grid point in order, 120 rows (10 fps over the 12 s) × 100 LEDs × RGB.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "fx/fx.h"

static const int kPts[] = {0, 15, 30, 50, 70, 85, 100};
static const int kN = 100, kWarm = 150;
static int kMeasure = 600, kEvery = 5;   // 120 picture rows either way

static bool wanted(const char* list, const char* id) {
    if (!list || !*list) return true;
    const size_t k = strlen(id);
    for (const char* p = list; (p = strstr(p, id)); p += k)
        if ((p == list || p[-1] == ',') && (p[k] == 0 || p[k] == ',')) return true;
    return false;
}

static int hueBucket(const Rgb& c) {   // -1 = grey / dark
    const int mx = std::max({int(c.r), int(c.g), int(c.b)}), mn = std::min({int(c.r), int(c.g), int(c.b)});
    if (mx < 30 || (mx - mn) * 4 < mx) return -1;
    float h;
    const float d = float(mx - mn);
    if (mx == c.r) h = fmodf((c.g - c.b) / d, 6.f);
    else if (mx == c.g) h = (c.b - c.r) / d + 2.f;
    else h = (c.r - c.g) / d + 4.f;
    if (h < 0) h += 6.f;
    return int(h * 2.f) % 12;
}

int main(int argc, char** argv) {
    if (argc < 2) { fprintf(stderr, "usage: fx_sweep OUT_DIR [ids]\n"); return 2; }
    const std::string dir = argv[1];
    bool mapped = false, music = false;
    for (int a = 3; a < argc; ++a) {
        if (!strcmp(argv[a], "mapped")) mapped = true;
        else if (!strcmp(argv[a], "music")) music = true;
        else if (!strcmp(argv[a], "long")) { kMeasure = 3000; kEvery = 25; }
    }
    FILE* js = fopen((dir + "/metrics.jsonl").c_str(), "w");
    for (uint8_t e = 0; e < fx::count(); ++e) {
        const EffectDef d = fx::def(e);
        if (argc > 2 && strcmp(argv[2], "all") != 0 && !wanted(argv[2], d.id)) continue;
        FILE* img = fopen((dir + "/" + d.id + ".rgb").c_str(), "wb");
        for (int si : kPts) for (int ii : kPts) {
            uint8_t sp = uint8_t(lround(si * 2.55)), ix = uint8_t(lround(ii * 2.55));
            if (mapped) { sp = fx::mapSpeed(e, sp); ix = fx::mapIntensity(e, ix); }
            std::vector<Rgb> px(kN), prev(kN);
            std::vector<uint8_t> arena(FX_ARENA_BYTES);
            std::vector<int> ext(kN, 0), dir_(kN, 0), cnt(kN, 0);
            Palette pal;
            pal.load(uint8_t(pal::find(d.defPal)));
            Rng rng(1234);
            Fx fx;
            fx.arena = arena.data(); fx.arenaSize = arena.size(); fx.rng = &rng; fx.pal = &pal;
            AudioFrame au;
            if (music) fx.audio = &au;
            fx.start(px.data(), kN);
            fx.intensity = ix; fx.speed = sp;
            const uint32_t q8 = uint32_t(64.0f * powf(2.0f, 4.0f * sp / 255.0f) + 0.5f);
            uint32_t acc = 0;
            double lit = 0, bri = 0, move = 0, jump = 0, edge = 0, blank = 0, strobe = 0, still = 0, prevMean = -1;
            double hue[12] = {0}, coloured = 0;
            uint32_t peaks = 0;
            for (int f = 0; f < kWarm + kMeasure; ++f) {
                acc += 20 * q8;
                uint32_t inc = acc >> 8; acc &= 0xFF; if (inc > 100) inc = 100;
                fx.dt = uint16_t(inc); fx.now += inc;
                if (music) {   // 120 bpm: a kick every 500 ms decays over 200 ms; mids and treble sway
                    const int t = f * 20, ph = t % 500;
                    const int kick = ph < 200 ? 230 * (200 - ph) / 200 : 0;
                    au.active = true;
                    au.peak = ph < 20;
                    au.volRaw = uint8_t(std::min(255, 70 + kick / 2 + int(40 * sinf(t / 900.f))));
                    au.vol = uint8_t((au.vol * 3 + au.volRaw) / 4);
                    for (int b = 0; b < 16; ++b)
                        au.bands[b] = uint8_t(std::min(255, b < 3 ? 40 + kick : int(60 + 50 * sinf(t / (300.f + 40 * b) + b) + (b > 10 ? (t % 250 < 30 ? 120 : 0) : 0))));
                    au.peakHz = 120;
                    ++au.seq;
                }
                fx.beginFrame(); d.fn(fx); ++fx.call;
                if (f < kWarm) { prev = px; continue; }
                const int m = f - kWarm;
                int on = 0; double sum = 0; bool same = true;
                for (int i = 0; i < kN; ++i) {
                    const Rgb& c = px[i];
                    const int b = c.r + c.g + c.b;
                    if (b > 40) ++on;
                    sum += b;
                    const int dd = c.dist(prev[i]);
                    if (dd) same = false;
                    move += dd; if (dd > 96) jump += 1;
                    if (i) edge += c.dist(px[i - 1]);
                    const int h = hueBucket(c);
                    if (h >= 0) { hue[h] += 1; coloured += 1; }
                    // swing counter: a reversal of more than 45 from the last extreme
                    if (m == 0) { ext[i] = b; dir_[i] = 0; }
                    else if (dir_[i] >= 0 && b > ext[i]) { ext[i] = b; dir_[i] = 1; }
                    else if (dir_[i] <= 0 && b < ext[i]) { ext[i] = b; dir_[i] = -1; }
                    else if (std::abs(b - ext[i]) > 45) { ++cnt[i]; dir_[i] = b > ext[i] ? 1 : -1; ext[i] = b; }
                }
                lit += on; bri += sum;
                if (on * 50 < kN) blank += 1;
                const double mean = sum / kN / 765.0;
                if (prevMean >= 0 && fabs(mean - prevMean) > 0.06) strobe += 1;
                if (m && same) still += 1;
                prevMean = mean;
                if (m % kEvery == 0)
                    for (int i = 0; i < kN; ++i) { const uint8_t c3[3] = {px[i].r, px[i].g, px[i].b}; fwrite(c3, 1, 3, img); }
                prev = px;
            }
            for (int i = 0; i < kN; ++i) peaks += cnt[i];
            const double t = double(kMeasure) * kN;
            int hues = 0;
            for (double h : hue) if (coloured > 0 && h / coloured >= 0.03) ++hues;
            fprintf(js, "{\"id\":\"%s\",\"s\":%d,\"i\":%d,\"lit\":%.1f,\"bri\":%.1f,\"move\":%.2f,\"jump\":%.2f,"
                        "\"edge\":%.2f,\"blank\":%.1f,\"strobe\":%.1f,\"still\":%.1f,\"peaks\":%.2f,\"hues\":%d,\"arena\":%u}\n",
                    d.id, si, ii, 100 * lit / t, 100 * bri / t / 765, 100 * move / t / 765, 100 * jump / t,
                    100 * edge / t / 765, 100 * blank / kMeasure, 100 * strobe / kMeasure, 100 * still / kMeasure,
                    double(peaks) / kN / (kMeasure / 50.0), hues, unsigned(fx.arenaPeak));
            fx.audio = nullptr;
        }
        fclose(img);
        fprintf(stderr, "%s\n", d.id);
    }
    fclose(js);
    return 0;
}
