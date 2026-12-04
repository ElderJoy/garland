#include "scene/scene.h"
#include <math.h>

void Scene::begin(Rgb* bufA, Rgb* bufB, uint8_t* arena, size_t arenaSize, uint16_t maxLeds, uint32_t seed) {
    _bufA = bufA;
    _bufB = bufB;
    _cur = bufA;
    _snap = bufB;
    _max = maxLeds;
    if (_n > _max) _n = _max;
    _fx_.arena = arena;
    _fx_.arenaSize = arenaSize;
    _fx_.rng = &_rng;
    _fx_.pal = &_pal;
    _rng.seed_(seed);
    for (uint8_t i = 0; i < kMaxEffects; ++i) _ix[i] = i < fx::count() ? fx::def(i).defIntensity : 128;
    memset(static_cast<void*>(bufA), 0, sizeof(Rgb) * maxLeds);
    memset(static_cast<void*>(bufB), 0, sizeof(Rgb) * maxLeds);
    loadPalette(_palIdx);
    restart(false);
}

void Scene::setLeds(uint16_t n) {
    if (n < 1) n = 1;
    if (n > _max) n = _max;
    if (n == _n) return;
    _n = n;
    memset(static_cast<void*>(_snap), 0, sizeof(Rgb) * _max);
    restart(false);
}

void Scene::loadPalette(uint8_t pal) {
    if (pal >= kCustomBase && pal < kCustomBase + kMaxCustom) {
        const Custom& c = _custom[pal - kCustomBase];
        if (c.n) { _pal.loadList(c.c, c.n, false, false); _palIdx = pal; return; }
        pal = 0;
    }
    if (pal == kCustomBase + kMaxCustom) { _palIdx = pal; return; }  // single colour already loaded
    if (pal >= pal::count()) pal = 0;
    _pal.load(pal);
    _palIdx = pal;
}

void Scene::play(uint8_t fxi, uint8_t pal) {
    _fx = fxi < fx::count() ? fxi : 0;
    if (pal != kNoPal) loadPalette(pal);
    _shuffleNext = _shuffle;
    restart(true);
    scheduleNext();
}

void Scene::setPalette(uint8_t pal) {
    loadPalette(pal);
    restart(true);
    scheduleNext();
}

void Scene::setSingleColor(Rgb c) {
    _pal.single(c);
    _palIdx = kCustomBase + kMaxCustom;
    restart(true);
}

void Scene::setCustom(uint8_t slot, const Custom& c) {
    if (slot >= kMaxCustom) return;
    _custom[slot] = c;
    if (_custom[slot].n > kMaxColors) _custom[slot].n = kMaxColors;
    if (_palIdx == kCustomBase + slot) setPalette(_palIdx);
}

void Scene::setSpeed(uint8_t s) {
    _speed = s;
    useSpeed(s);
}

void Scene::useSpeed(uint8_t s) {
    _speedLive = s;
    s = fx::mapSpeed(_fx, s);     // the slider covers only the effect's good range
    _fx_.speed = s;
    // 0 → 0.25x, 128 → ~1x, 255 → 4x (exponential, Q8)
    _speedQ8 = uint16_t(64.0f * powf(2.0f, 4.0f * s / 255.0f) + 0.5f);
}

void Scene::setIntensity(uint8_t ix) {
    _ix[_fx] = ix;
    _ixLive = ix;
    _fx_.intensity = fx::mapIntensity(_fx, ix);
}

void Scene::setShuffle(bool on) {
    if (on == _shuffle) return;
    _shuffle = on;
    if (on) return;               // the next effect gets random values
    useSpeed(_speed);             // off: the saved values come back at once
    _ixLive = _ix[_fx];
    _fx_.intensity = fx::mapIntensity(_fx, _ixLive);
    ++_changes;
}

void Scene::calibrate(uint16_t n) {
    _calib = n > _max ? _max : n;
}

void Scene::restart(bool crossfade) {
    if (crossfade && _started) {
        Rgb* t = _snap;           // freeze what is visible now
        _snap = _cur;
        _cur = t;
        if (_fading) {            // a fade in progress: freeze the blended picture instead
            for (uint16_t i = 0; i < _n; ++i) _snap[i] = pixel(i);
        }
        _fading = true;
        _fadeStart = _lastMs;
    } else {
        _fading = false;
    }
    _fx_.start(_cur, _n);
    if (_shuffleNext) {
        // 10 % steps like the page sliders: speed 20..80 %, intensity 20..90 %
        useSpeed(uint8_t((20 + 10 * _rng.below(7)) * 255 / 100));
        _ixLive = uint8_t((20 + 10 * _rng.below(8)) * 255 / 100);
        _shuffleNext = false;
    } else if (!_shuffle) {       // shuffled: a palette change keeps the random values
        useSpeed(_speed);
        _ixLive = _ix[_fx];
    } else {
        useSpeed(_speedLive);     // re-map for this effect (play() may have changed it)
    }
    _fx_.intensity = fx::mapIntensity(_fx, _ixLive);
    _started = true;
    ++_changes;
}

uint8_t Scene::pickFx() {
    const uint8_t cnt = fx::count();
    uint8_t cand[kMaxEffects], k = 0;
    for (uint8_t i = 0; i < cnt; ++i)
        if (_fxMask.has(i) && i != _fx) cand[k++] = i;
    return k ? cand[_rng.below(k)] : _fx;
}

uint8_t Scene::pickPal() {
    uint8_t cand[64 + kMaxCustom], k = 0;
    const uint8_t cnt = pal::count();
    for (uint8_t i = 0; i < cnt && i < 64; ++i)
        if ((_palMask >> i) & 1 && i != _palIdx) cand[k++] = i;
    for (uint8_t s = 0; s < kMaxCustom; ++s)   // custom palettes join rotation when defined and ticked (bits 60..63)
        if (_custom[s].n && ((_palMask >> (60 + s)) & 1) && uint8_t(kCustomBase + s) != _palIdx) cand[k++] = kCustomBase + s;
    return k ? cand[_rng.below(k)] : _palIdx;
}

void Scene::next() {
    const uint8_t f = pickFx();
    const uint8_t p = fx::ownPalette(f) ? kNoPal : pickPal();
    play(f, p);
}

void Scene::scheduleNext() {
    _nextDue = false;
    _busySince = 0;
    if (_rotateMs == kRotateNever) return;
    const uint32_t d = _rotateMs == kRotateRandom ? uint32_t(_rng.range(ROTATE_MIN_MS, ROTATE_MAX_MS)) : _rotateMs;
    _nextAt = _lastMs + d;
    _nextDue = true;
}

uint32_t Scene::msToNext(uint32_t nowMs) const {
    if (!_nextDue || _hold || !_on) return kRotateNever;
    const int32_t left = int32_t(_nextAt - nowMs);
    return left > 0 ? uint32_t(left) : 0;
}

bool Scene::render(uint32_t nowMs) {
    if (!_started) return false;
    const uint32_t realDt = _lastMs ? nowMs - _lastMs : 0;
    _lastMs = nowMs;
    if (!_nextDue && _rotateMs != kRotateNever) scheduleNext();

    // power fade: 0.5 s
    const uint8_t level0 = _level;
    const bool fading0 = _fading;
    const uint16_t lstep = uint16_t(realDt * 255u / 500u + 1);
    if (_on) _level = _level + lstep > 255 ? 255 : uint8_t(_level + lstep);
    else _level = _level > lstep ? uint8_t(_level - lstep) : 0;

    // off and faded out: the effect and its clock stand still, scene change waits
    if (!_on && _level == 0 && !_calib && !_test) {
        _paused = true;
        return _level != level0;
    }
    if (_paused) {   // switched on again: a full scene period from now
        _paused = false;
        if (_rotateMs != kRotateNever) scheduleNext();
    }

    // rotation
    if (_nextDue && !_hold && int32_t(nowMs - _nextAt) >= 0) {
        if (_fx_.busy && (_busySince == 0 || nowMs - _busySince < ROTATE_BUSY_MAX_MS)) {
            if (_busySince == 0) _busySince = nowMs;
        } else {
            next();
        }
    }

    // effect clock follows the speed slider
    _clockAcc += realDt * _speedQ8;
    uint32_t inc = _clockAcc >> 8;
    _clockAcc &= 0xFF;
    if (inc > 100) inc = 100;
    _fx_.dt = uint16_t(inc);
    _fx_.now += inc;

    if (_fading && nowMs - _fadeStart >= FADE_MS) _fading = false;

    if (_calib) {
        for (uint16_t i = 0; i < _calib; ++i) _cur[i] = Rgb(40, 40, 40);
        _cur[_calib - 1] = Rgb(255, 0, 0);
        _fx_.still = false;   // the pattern overwrote the effect's frame: it draws again afterwards
        _fading = false;
        _glitterN = 0;
        return true;
    }

    if (_test) {
        for (uint16_t i = 0; i < _n; ++i) _cur[i] = _testColor;
        _fx_.still = false;
        _fading = false;
        _glitterN = 0;
        return true;
    }

    if (_level == 0) return _level != level0;   // off: skip the effect, output sends black

    // a still effect (fx.still) drew a frame that only a new palette, LED count (both restart it) or intensity changes
    const bool draw = !_fx_.still || !_fx_.call || _fx_.intensity != _stillIx;
    if (draw) {
        _fx_.audio = _audio;
        _fx_.beginFrame();
        const EffectDef d = fx::def(_fx);
        d.fn(_fx_);
        ++_fx_.call;
        _stillIx = _fx_.intensity;
    }

    // glitter overlay (FastLED DemoReel100 addGlitter): sparks decided per frame
    _glitterN = 0;
    if (_glitterOn) {
        const uint8_t tries = uint8_t(1 + _n / 100);
        for (uint8_t t = 0; t < tries && _glitterN < 8; ++t)
            if (_rng.chance(_glitterDensity / 2)) _glitter[_glitterN++] = uint16_t(_rng.below(_n));
    }
    return draw || _glitterOn || _fading || fading0 || _level != level0;
}

Rgb Scene::pixel(uint16_t i) const {
    if (_calib) return i < _calib ? _cur[i] : Rgb();
    if (i >= _n) return Rgb();
    if (!_fading) return _cur[i];
    const uint32_t el = _lastMs - _fadeStart;
    const uint8_t w = el >= FADE_MS ? 255 : uint8_t(el * 255u / FADE_MS);
    return _snap[i].lerp(_cur[i], w);
}
