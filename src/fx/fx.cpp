#include "fx/fx.h"

// ---- Fx ----
void Fx::start(Rgb* buf, uint16_t count) {
    px = buf;
    n = count;
    call = 0;
    step = 0;
    aux0 = aux1 = 0;
    busy = false;
    still = false;
    stepAcc = 0;
    arenaPeak = 0;
    memset(static_cast<void*>(buf), 0, sizeof(Rgb) * count);
    if (arena) memset(arena, 0, arenaSize);
}

void Fx::beginFrame() { arenaUsed = 0; }

void* Fx::allocBytes(size_t bytes, size_t align) {
    size_t at = (arenaUsed + align - 1) & ~(align - 1);
    if (!arena || at + bytes > arenaSize) return nullptr;
    arenaUsed = at + bytes;
    if (arenaUsed > arenaPeak) arenaPeak = arenaUsed;
    return arena + at;
}

uint16_t Fx::steps(uint16_t periodMs) {
    if (periodMs == 0) periodMs = 1;
    if (call == 0) { stepAcc = 0; return 1; }      // first frame: one step, so something shows
    stepAcc += dt;
    uint16_t k = uint16_t(stepAcc / periodMs);
    stepAcc -= uint32_t(k) * periodMs;
    if (k > 4) { k = 4; stepAcc = 0; }
    return k;
}

// ---- registry tables ----
#define EFFECT(id, fn, meta, pal, ix)                     \
    static const char fx_id_##id[] PROGMEM = #id;         \
    static const char fx_meta_##id[] PROGMEM = meta;      \
    static const char fx_pal_##id[] PROGMEM = #pal;
#include "fx/effects.def"
#undef EFFECT

#define EFFECT(id, fn, meta, pal, ix) {fx_id_##id, fx_meta_##id, fn, fx_pal_##id, ix},
static const EffectDef kEffects[] PROGMEM = {
#include "fx/effects.def"
};
#undef EFFECT

static_assert(sizeof(kEffects) / sizeof(kEffects[0]) <= 192, "effect rotation mask (FxMask, scene.h kMaxEffects) is 192 bits");

// effect index by id, so a TUNE line naming an unknown effect fails to compile
#define EFFECT(id, fn, meta, pal, ix) FXI_##id,
enum : uint8_t {
#include "fx/effects.def"
};
#undef EFFECT

struct TuneRow { uint8_t fx; EffectTune t; };
#define P8(pct) uint8_t(((pct) * 255 + 50) / 100)
#define TUNE(id, sLo, sHi, iLo, iHi) {FXI_##id, {P8(sLo), P8(sHi), P8(iLo), P8(iHi)}},
static const TuneRow kTune[] PROGMEM = {
#if FX_MINI
    TUNE(solid, 0, 100, 0, 100)
#else
#include "fx/effects_tune.def"
#endif
};
#undef TUNE
#undef P8

static uint8_t lerp255(uint8_t lo, uint8_t hi, uint8_t v) {
    return uint8_t(lo + (uint32_t(hi - lo) * v + 127) / 255);
}

namespace fx {
uint8_t count() { return uint8_t(sizeof(kEffects) / sizeof(kEffects[0])); }

EffectDef def(uint8_t index) {
    EffectDef d;
    memcpy_P(&d, &kEffects[index < count() ? index : 0], sizeof(d));
    return d;
}

int find(const char* id) {
    for (uint8_t i = 0; i < count(); ++i)
        if (strcmp_P(id, def(i).id) == 0) return i;
    return -1;
}

void name(uint8_t index, char* out, size_t size) {
    const char* m = def(index).meta;
    size_t i = 0;
    for (; i + 1 < size; ++i) {
        const char c = char(pgm_read_byte(m + i));
        if (c == 0 || c == '@') break;
        out[i] = c;
    }
    out[i] = 0;
}

bool ownPalette(uint8_t index) {
    const char* m = def(index).meta;
    bool inFlags = false;
    for (size_t i = 0;; ++i) {
        const char c = char(pgm_read_byte(m + i));
        if (c == 0) return false;
        if (c == ';') {
            if (inFlags) return false;   // second ';' starts the tags
            inFlags = true;
        }
        else if (inFlags && c == 'p') return true;
    }
}

static int tuneRow(uint8_t index) {
    for (size_t k = 0; k < sizeof(kTune) / sizeof(kTune[0]); ++k)
        if (pgm_read_byte(&kTune[k].fx) == index) return int(k);
    return -1;
}

bool hasTune(uint8_t index) { return tuneRow(index) >= 0; }

EffectTune tune(uint8_t index) {
    EffectTune t{0, 255, 0, 255};
    const int k = tuneRow(index);
    if (k >= 0) memcpy_P(&t, &kTune[k].t, sizeof(t));
    return t;
}

uint8_t mapSpeed(uint8_t index, uint8_t slider) { const EffectTune t = tune(index); return lerp255(t.sLo, t.sHi, slider); }
uint8_t mapIntensity(uint8_t index, uint8_t slider) { const EffectTune t = tune(index); return lerp255(t.iLo, t.iHi, slider); }
}  // namespace fx
