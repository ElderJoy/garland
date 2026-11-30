// Batch 2, smooth fields: Noise, Plasma, Lake, Aurora.
#include "fx/fx.h"
#include "fx/noise.h"

// From WLED v0.14.4 mode_noise16_1 "Noise 1" (Andrew Tuline / FastLED NoisePlusPalette, MIT):
// palette through 2D Perlin noise drifting along the strip. Intensity = zoom (bigger = finer).
void fxNoise(Fx& fx) {
    const uint32_t step = uint32_t(4 + (fx.intensity >> 1)) << 8;        // noise units per LED, Q8
    const uint32_t x0 = fx.now << 4;                                     // slow drift along the strip
    const uint32_t y = fx.now << 6;                                      // the field evolves
    for (uint16_t i = 0; i < fx.n; ++i) {
        const uint8_t v = uint8_t(m8::inoise16(x0 + i * step, y) >> 8);
        fx.px[i] = fx.color(m8::sin8(uint8_t(v * 3)));
    }
}

// From WLED v0.14.4 mode_plasma (Andrew Tuline FastLED-Demos plasma, MIT): two interfering waves
// with a slowly breathing dark band. Intensity = brightness (less dark band).
void fxPlasma(Fx& fx) {
    if (fx.call == 0) fx.aux0 = uint16_t(fx.rnd(2));
    const uint32_t t = fx.now;
    const uint8_t thisPhase = m8::beatsin8(uint16_t(6 + fx.aux0), uint8_t(-64), 64, t);
    const uint8_t thatPhase = m8::beatsin8(uint16_t(7 + fx.aux0), uint8_t(-64), 64, t);
    const uint8_t dip = m8::beatsin8(7, 0, uint8_t(128 - (fx.intensity >> 1)), t);
    for (uint16_t i = 0; i < fx.n; ++i) {
        const uint8_t idx = uint8_t(m8::cubicwave8(uint8_t(i * 14u + thisPhase)) / 2 +
                                    m8::cos8(uint8_t(i * 9u + thatPhase)) / 2);   // WLED speed 128 factors
        fx.px[i] = fx.color(idx).scaled(m8::qsub8(idx, dip));
    }
}

// From WLED v0.14.4 mode_lake (Andrew Tuline, MIT): calm, like a lake at night.
// Intensity = depth of the dark troughs.
void fxLake(Fx& fx) {
    const uint32_t t = fx.now;
    const uint8_t sp = 12;                                               // WLED speed 128 / 10
    const uint8_t wave1 = m8::beatsin8(sp + 2, uint8_t(-64), 64, t);
    const uint8_t wave2 = m8::beatsin8(sp + 1, uint8_t(-64), 64, t);
    const uint8_t wave3 = m8::beatsin8(sp + 2, 0, uint8_t((fx.intensity * 5u) >> 3), t);   // 128 → 80 as WLED
    for (uint16_t i = 0; i < fx.n; ++i) {
        const uint8_t idx = uint8_t(m8::cos8(uint8_t(i * 15u + wave1)) / 2 +
                                    m8::cubicwave8(uint8_t(i * 23u + wave2)) / 2);
        const uint8_t lum = idx > wave3 ? uint8_t(idx - wave3) : 0;
        fx.px[i] = fx.color(idx).scaled(lum);
    }
}

// From WLED v0.14.4 mode_aurora (MIT), floats replaced by fixed point: soft waves of light that
// drift, swell and fade over a faint backlight. Intensity = number of waves (2..12).
namespace {
struct AuroraWave {
    int32_t center;      // Q8 pixels
    int16_t speed;       // Q8 pixels per 24 ms step, signed
    uint16_t ttl, age;   // steps
    uint16_t width;      // half width, pixels (≥ 1)
    uint16_t inv;        // 65536 / width (capped)
    Rgb color;
    uint8_t alpha;       // 153..255
};

void auroraInit(Fx& fx, AuroraWave& w) {
    const uint16_t n = fx.n;
    w.ttl = uint16_t(fx.rng->range(500, 1501));
    w.color = fx.color(fx.rng->u8());
    const uint8_t top = w.color.r > w.color.g ? (w.color.r > w.color.b ? w.color.r : w.color.b) : (w.color.g > w.color.b ? w.color.g : w.color.b);
    if (top) w.color = Rgb(uint8_t(w.color.r * 255u / top), uint8_t(w.color.g * 255u / top), uint8_t(w.color.b * 255u / top));   // full brightness: dark palette entries made it 1-4 % bright
    w.alpha = uint8_t(fx.rng->range(60, 101) * 255 / 100);
    w.age = 0;
    w.width = uint16_t(fx.rng->range(n / 12, n / 5));   // wider than WLED's n/20..n/6: short strips looked empty
    if (!w.width) w.width = 1;
    w.inv = uint16_t(w.width == 1 ? 65535u : 65536u / w.width);
    w.center = int32_t(fx.rnd(101) * n * 256u / 100u);
    // WLED: random(10..30)/100 * 6 / 255 * speed(128) px per frame → Q8 r*771/100
    const int16_t s = int16_t(fx.rng->range(10, 31) * 771 / 100);
    w.speed = fx.rng->coin() ? int16_t(-s) : s;
}
}  // namespace

void fxAurora(Fx& fx) {
    const uint16_t maxWaves = 12;
    AuroraWave* waves = fx.alloc<AuroraWave>(maxWaves);
    if (!waves) { m8::fill(fx.px, fx.n, fx.color(0)); return; }
    const uint16_t count = uint16_t(2 + (uint32_t(fx.intensity) * (maxWaves - 2) + 127) / 255);

    for (uint16_t k = fx.steps(24); k; --k)
        for (uint16_t j = 0; j < count; ++j) {
            AuroraWave& w = waves[j];
            w.center += w.speed;
            ++w.age;
            const int32_t wq = int32_t(w.width) << 8;
            if (w.age > w.ttl || w.center + wq < 0 || w.center - wq > int32_t(fx.n) << 8)
                auroraInit(fx, w);                    // zeroed (new) waves have ttl 0: start at once
        }

    // per-wave strength (age × alpha), once per frame
    uint8_t gain[maxWaves];
    for (uint16_t j = 0; j < count; ++j) {
        const AuroraWave& w = waves[j];
        const uint16_t half = uint16_t(w.ttl / 2 ? w.ttl / 2 : 1);
        const uint16_t left = w.age < w.ttl ? uint16_t(w.ttl - w.age) : 0;
        uint32_t ageF = (w.age < half ? w.age : left) * 255u / half;
        if (ageF > 255) ageF = 255;
        gain[j] = m8::scale8(uint8_t(ageF), w.alpha);
    }

    const Rgb back(2, 2, 2);
    for (uint16_t i = 0; i < fx.n; ++i) {
        Rgb mix = back;
        const int32_t x = int32_t(i) << 8;
        for (uint16_t j = 0; j < count; ++j) {
            const AuroraWave& w = waves[j];
            int32_t off = x - w.center;
            if (off < 0) off = -off;
            if (off > (int32_t(w.width) << 8) || !gain[j]) continue;
            uint32_t of = (uint32_t(off) * w.inv) >> 16;              // 0..256 = offset / width
            if (of > 255) of = 255;
            const uint8_t k = m8::scale8(uint8_t(255 - of), gain[j]);
            if (k) mix.add(w.color.scaled(k));
        }
        fx.px[i] = mix;
    }
}
