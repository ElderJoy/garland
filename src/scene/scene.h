// What plays: current effect + palette, rotation through the ticked ones, crossfade, glitter,
// power fade and the LED-count calibration pattern. No hardware access: led/output reads
// the composed frame through pixel()/glitter*() and level().
#pragma once

#include "platform.h"
#include "config.h"
#include "fx/fx.h"

constexpr uint8_t kMaxEffects = 192;

// Which effects are ticked for rotation: one bit per effect, up to kMaxEffects.
struct FxMask {
    uint64_t w[kMaxEffects / 64] = {~0ull, ~0ull, ~0ull};
    static FxMask none() { FxMask m; for (uint64_t& x : m.w) x = 0; return m; }
    bool has(uint8_t i) const { return i < kMaxEffects && ((w[i >> 6] >> (i & 63)) & 1); }
    void set(uint8_t i) { if (i < kMaxEffects) w[i >> 6] |= 1ull << (i & 63); }
    void clear(uint8_t i) { if (i < kMaxEffects) w[i >> 6] &= ~(1ull << (i & 63)); }
};

class Scene {
public:
    static constexpr uint8_t kNoPal = 0xFF;
    static constexpr uint8_t kMaxCustom = 4;
    static constexpr uint8_t kCustomBase = 200;   // palette index of custom slot k = 200 + k
    static constexpr uint32_t kRotateRandom = 0;  // rotateMs = 0 → 15..30 s random
    static constexpr uint32_t kRotateNever = 0xFFFFFFFFu;

    static constexpr uint8_t kMaxColors = 16;  // per custom palette (Palette::kMaxClean)

    struct Custom { Rgb c[kMaxColors]; uint8_t n = 0; };

    // buffers are owned by the caller and sized for maxLeds; arena ≥ FX_ARENA_BYTES
    void begin(Rgb* bufA, Rgb* bufB, uint8_t* arena, size_t arenaSize, uint16_t maxLeds, uint32_t seed);

    // ---- controls (all take effect immediately) ----
    void setLeds(uint16_t n);
    void play(uint8_t fx, uint8_t pal = kNoPal);   // kNoPal keeps the current palette
    void setPalette(uint8_t pal);                  // restarts the effect with a crossfade (ESPurna behaviour)
    void next();                                   // next scene from the rotation lists
    void setPower(bool on) { _on = on; }
    void setSpeed(uint8_t s);
    void setIntensity(uint8_t ix);                 // for the current effect; remembered per effect
    void setShuffle(bool on);                      // on: each new effect gets a random speed and intensity
    void setGlitter(bool on, uint8_t density = 0) { _glitterOn = on; if (density) _glitterDensity = density; }
    void setRotation(uint32_t ms) { _rotateMs = ms; scheduleNext(); }
    void setHold(bool hold) { _hold = hold; if (!hold) scheduleNext(); }
    void setLists(const FxMask& fxMask, uint64_t palMask) { _fxMask = fxMask; _palMask = palMask; }
    void setCustom(uint8_t slot, const Custom& c);
    void calibrate(uint16_t n);                    // 0 = off; else light 1..n with n red
    void test(bool on, Rgb c = Rgb()) { _test = on; _testColor = c; }   // whole strip one colour (colour-order check)
    bool testing() const { return _test; }
    void setAudio(const AudioFrame* a) { _audio = a; }
    void setSingleColor(Rgb c);                    // palette = one colour (custom slot 3 is not used)

    // ---- frame ----
    bool render(uint32_t nowMs);                   // advances clocks, rotation, runs the effect; false = picture unchanged
    Rgb pixel(uint16_t i) const;                   // composed colour (crossfade applied), before brightness
    uint16_t leds() const { return _calib ? _calib : _n; }
    uint8_t level() const { return _level; }       // power fade 0..255
    uint8_t glitterCount() const { return _glitterN; }
    uint16_t glitterAt(uint8_t k) const { return _glitter[k]; }

    // ---- state for the UI ----
    uint8_t fxIndex() const { return _fx; }
    uint8_t palIndex() const { return _palIdx; }
    uint8_t speed() const { return _speed; }           // the saved value; shuffle never changes it
    uint8_t intensity() const { return _ix[_fx]; }     // the saved value of the current effect
    uint8_t liveSpeed() const { return _speedLive; }   // what plays now (random while shuffled)
    uint8_t liveIntensity() const { return _ixLive; }
    uint8_t effectSpeed() const { return _fx_.speed; }          // after the range mapping
    uint8_t effectIntensity() const { return _fx_.intensity; }
    bool shuffle() const { return _shuffle; }
    uint8_t intensityOf(uint8_t fx) const { return _ix[fx]; }
    void setIntensityOf(uint8_t fx, uint8_t v) { if (fx < kMaxEffects) _ix[fx] = v; }
    bool power() const { return _on; }
    bool hold() const { return _hold; }
    bool glitter() const { return _glitterOn; }
    uint8_t glitterDensity() const { return _glitterDensity; }
    uint32_t rotation() const { return _rotateMs; }
    const FxMask& fxMask() const { return _fxMask; }
    uint64_t palMask() const { return _palMask; }
    uint32_t msToNext(uint32_t nowMs) const;
    const Custom& custom(uint8_t slot) const { return _custom[slot % kMaxCustom]; }
    size_t arenaPeak() const { return _fx_.arenaPeak; }
    uint32_t changes() const { return _changes; }   // bumps on every scene change (for UI push)

private:
    void restart(bool crossfade);
    void loadPalette(uint8_t pal);
    void useSpeed(uint8_t s);
    void scheduleNext();
    uint8_t pickFx();
    uint8_t pickPal();

    Rgb* _bufA = nullptr;
    Rgb* _bufB = nullptr;
    Rgb* _cur = nullptr;
    Rgb* _snap = nullptr;
    uint16_t _max = 0, _n = DEFAULT_LEDS, _calib = 0;
    Fx _fx_;
    Rng _rng;
    Palette _pal;
    Custom _custom[kMaxCustom];
    uint8_t _ix[kMaxEffects];

    uint8_t _fx = 0, _palIdx = 0;
    uint8_t _speed = DEFAULT_SPEED, _speedLive = DEFAULT_SPEED, _ixLive = 128;
    bool _shuffle = false, _shuffleNext = false;
    uint16_t _speedQ8 = 256;
    uint32_t _clockAcc = 0;

    bool _on = true, _hold = false, _glitterOn = false;
    uint8_t _glitterDensity = 64, _glitterN = 0;
    uint16_t _glitter[8];
    uint8_t _level = 255;

    FxMask _fxMask;
    uint64_t _palMask = ~0ull;
    uint32_t _rotateMs = kRotateRandom;
    uint32_t _nextAt = 0, _busySince = 0;
    bool _nextDue = false;

    uint32_t _lastMs = 0, _fadeStart = 0, _now = 0;
    bool _fading = false, _started = false, _test = false, _paused = false;
    uint8_t _stillIx = 0;   // the intensity a still effect last drew with
    Rgb _testColor;
    const AudioFrame* _audio = nullptr;
    uint32_t _changes = 0;
};
