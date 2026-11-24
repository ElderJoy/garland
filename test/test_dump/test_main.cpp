// Renders effects as images for a look by eye (not a pass/fail test): one row per frame, one column
// per LED, 144 LEDs, 10 s at 50 fps, as binary PPM files.
//   DUMP_DIR=/some/dir DUMP_FX=curiouseyes,inchworm pio test -e native -f test_dump
// DUMP_FX empty = every effect. Convert with any image tool (e.g. PIL) to PNG.
#include <unity.h>
#include <vector>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fx/fx.h"

static bool wanted(const char* id) {
    const char* list = getenv("DUMP_FX");
    if (!list || !*list) return true;
    const size_t k = strlen(id);
    for (const char* p = list; (p = strstr(p, id)); p += k)
        if ((p == list || p[-1] == ',') && (p[k] == 0 || p[k] == ',')) return true;
    return false;
}

static void dump() {
    const char* dir = getenv("DUMP_DIR");
    if (!dir || !*dir) TEST_IGNORE_MESSAGE("set DUMP_DIR");
    const uint16_t n = 144;
    const char* fs = getenv("DUMP_FRAMES");   // default 500 = 10 s
    const uint32_t frames = fs ? uint32_t(atoi(fs)) : 500;
    for (uint8_t e = 0; e < fx::count(); ++e) {
        if (!wanted(fx::def(e).id)) continue;
        std::vector<Rgb> px(n);
        std::vector<uint8_t> arena(FX_ARENA_BYTES);
        Palette pal;
        pal.load(uint8_t(pal::find(fx::def(e).defPal)));
        Rng rng(1234);
        Fx fx;
        fx.arena = arena.data(); fx.arenaSize = arena.size(); fx.rng = &rng; fx.pal = &pal;
        fx.start(px.data(), n);
        fx.intensity = fx::def(e).defIntensity;
        char path[512];
        snprintf(path, sizeof path, "%s/fun_%s.ppm", dir, fx::def(e).id);
        FILE* f = fopen(path, "wb");
        TEST_ASSERT_NOT_NULL(f);
        fprintf(f, "P6\n%u %u\n255\n", n, frames);
        for (uint32_t t = 0; t < frames; ++t) {
            fx.dt = 20; fx.now += 20; fx.beginFrame(); fx::def(e).fn(fx); ++fx.call;
            for (uint16_t i = 0; i < n; ++i) { const uint8_t c[3] = {px[i].r, px[i].g, px[i].b}; fwrite(c, 1, 3, f); }
        }
        fclose(f);
        printf("DUMP %s\n", path);
    }
}

int main() { UNITY_BEGIN(); RUN_TEST(dump); return UNITY_END(); }
