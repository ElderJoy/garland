#include "pal/palette.h"
#include "pal/gamma.h"

// ---- PROGMEM tables generated from palettes.def ----
#define PAL_LIST(id, name, group, flags, ...)                         \
    static const char pal_id_##id[] PROGMEM = #id;                    \
    static const char pal_name_##id[] PROGMEM = name;                 \
    static const uint32_t pal_data_##id[] PROGMEM = {__VA_ARGS__};
#define PAL_GRAD(id, name, group, flags, ...)                         \
    static const char pal_id_##id[] PROGMEM = #id;                    \
    static const char pal_name_##id[] PROGMEM = name;                 \
    static const uint8_t pal_data_##id[] PROGMEM = {__VA_ARGS__};
#include "pal/palette_table.def"
#undef PAL_LIST
#undef PAL_GRAD

#define PAL_LIST(id, name, group, flags, ...) \
    {pal_id_##id, pal_name_##id, pal_data_##id, uint8_t(sizeof(pal_data_##id) / 4), PalKind::List, uint8_t(flags), group},
#define PAL_GRAD(id, name, group, flags, ...) \
    {pal_id_##id, pal_name_##id, pal_data_##id, uint8_t(sizeof(pal_data_##id) / 4), PalKind::Gradient, uint8_t(flags), group},
static const PaletteDef kPalettes[] PROGMEM = {
#include "pal/palette_table.def"
};
#undef PAL_LIST
#undef PAL_GRAD

static_assert(sizeof(kPalettes) / sizeof(kPalettes[0]) < 64, "palette rotation mask is 64 bits");

namespace pal {
uint8_t count() { return uint8_t(sizeof(kPalettes) / sizeof(kPalettes[0])); }
PaletteDef def(uint8_t index) {
    PaletteDef d;
    memcpy_P(&d, &kPalettes[index < count() ? index : 0], sizeof(d));
    return d;
}
int find(const char* id) {
    for (uint8_t i = 0; i < count(); ++i)
        if (strcmp_P(id, def(i).id) == 0) return i;
    return -1;
}
}  // namespace pal

// ---- linearising F_PREGAMMA data: smallest x with curve[x] >= v ----
static uint8_t ungamma(uint8_t v) {
    if (v == 0) return 0;
    uint8_t lo = 0, hi = 255;
    while (lo < hi) {
        const uint8_t mid = uint8_t((lo + hi) >> 1);
        if (pgm_read_byte(&kBriCurve[mid]) >= v) hi = mid; else lo = uint8_t(mid + 1);
    }
    return lo;
}
static Rgb ungamma(Rgb c) { return Rgb(ungamma(c.r), ungamma(c.g), ungamma(c.b)); }

// ---- Palette ----
void Palette::setClean(const Rgb* c, uint8_t n) {
    _nclean = 0;
    for (uint8_t i = 0; i < n && _nclean < kMaxClean; ++i)
        if (_nclean == 0 || _clean[_nclean - 1] != c[i]) _clean[_nclean++] = c[i];
    if (_nclean > 1 && _clean[0] == _clean[_nclean - 1]) --_nclean;  // cyclic duplicate
    if (_nclean == 0) { _clean[0] = Rgb(0xFFFFFF); _nclean = 1; }
}

void Palette::load(uint8_t index) {
    const PaletteDef d = pal::def(index);
    const bool bright = d.flags & F_BRIGHT, pregamma = d.flags & F_PREGAMMA;
    if (d.kind == PalKind::List) {
        Rgb c[kMaxClean];
        const uint8_t n = d.count > kMaxClean ? kMaxClean : d.count;
        for (uint8_t i = 0; i < n; ++i) c[i] = Rgb(pgm_read_dword(static_cast<const uint32_t*>(d.data) + i));
        loadList(c, n, bright, pregamma);
    } else {
        uint8_t stops[4 * 20];
        const uint8_t n = d.count > 20 ? 20 : d.count;
        memcpy_P(stops, d.data, size_t(n) * 4);
        loadGradient(stops, n, bright, pregamma);
    }
}

// Same result as the ESPurna garland's getPalColor(k / 256.0): cyclic linear blend.
void Palette::loadList(const Rgb* colors, uint8_t n, bool bright, bool pregamma) {
    if (n == 0) { single(Rgb(0xFFFFFF)); return; }
    Rgb c[kMaxClean];
    if (n > kMaxClean) n = kMaxClean;
    for (uint8_t i = 0; i < n; ++i) c[i] = pregamma ? ungamma(colors[i]) : colors[i];
    for (uint16_t k = 0; k < 256; ++k) {
        const uint16_t pos = uint16_t(k * n);     // 8.8 fixed point position in the list
        const uint8_t i0 = uint8_t((pos >> 8) % n), i1 = uint8_t((i0 + 1) % n);
        _lut[k] = c[i0].lerp(c[i1], uint8_t(pos & 0xFF));
    }
    setClean(c, n);
    _bright = bright;
}

void Palette::loadGradient(const uint8_t* s, uint8_t n, bool bright, bool pregamma) {
    if (n == 0) { single(Rgb(0xFFFFFF)); return; }
    Rgb c[20];
    for (uint8_t i = 0; i < n && i < 20; ++i) {
        const Rgb raw(s[4 * i + 1], s[4 * i + 2], s[4 * i + 3]);
        c[i] = pregamma ? ungamma(raw) : raw;
    }
    uint8_t seg = 0;
    for (uint16_t k = 0; k < 256; ++k) {
        while (seg + 1 < n && k > s[4 * (seg + 1)]) ++seg;
        if (seg + 1 >= n) { _lut[k] = c[n - 1]; continue; }
        const uint8_t a = s[4 * seg], b = s[4 * (seg + 1)];
        if (k <= a || b == a) { _lut[k] = c[seg]; continue; }
        _lut[k] = c[seg].lerp(c[seg + 1], uint8_t(((k - a) * 255u) / (b - a)));
    }
    setClean(c, n > 20 ? 20 : n);
    _bright = bright;
}

void Palette::single(Rgb c) {
    for (uint16_t k = 0; k < 256; ++k) _lut[k] = c;
    _clean[0] = c;
    _nclean = 1;
    _bright = true;
}

Rgb Palette::rndNeighborInterp(Rng& r) const {
    const uint8_t i0 = uint8_t(r.below(_nclean));
    return _clean[i0].lerp(_clean[(i0 + 1) % _nclean], r.u8());
}

Rgb Palette::rndInterp(Rng& r) const {
    const uint8_t i0 = uint8_t(r.below(_nclean)), i1 = uint8_t(r.below(_nclean));
    return _clean[i0].lerp(_clean[i1], r.u8());
}

Rgb Palette::contrast(Rgb prev, Rng& r) const {
    Rgb best = rndInterp(r);
    int bestDiff = prev.dist(best);
    for (uint8_t tries = 1; bestDiff <= 220 && tries < 10; ++tries) {
        const Rgb c = rndInterp(r);
        const int d = prev.dist(c);
        if (d > bestDiff) { bestDiff = d; best = c; }
    }
    return best;
}

Rgb Palette::farClean(Rgb ref) const {
    Rgb best = _clean[0];
    int bestDiff = -1;
    for (uint8_t i = 0; i < _nclean; ++i) {
        const int d = ref.dist(_clean[i]);
        if (d > bestDiff) { bestDiff = d; best = _clean[i]; }
    }
    return best;
}
