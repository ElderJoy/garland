// The effect contract. An effect is a plain function `void fxName(Fx&)` called once per frame.
//
// Rules (checked by the host tests in test/test_effects):
//   * write only px[0 .. n-1]; n can be anything from 1 to MAX_LEDS — use uint16_t indices
//   * no heap: keep state in fx.step/aux0/aux1 or in fx.alloc<T>(count) (zeroed on the first frame)
//   * if fx.alloc returns nullptr, draw something simple (e.g. fill with fx.pal.at(0)) and return
//   * no floats per LED; integer / fixed-point math (fx/math8.h)
//   * time: either compute from fx.now (new effects), or run fixed steps with fx.steps(periodMs)
//     (ported per-step algorithms); both follow the speed slider automatically
//   * a frame that cannot change over time: set fx.still (the scene then skips the calls and the LED sends)
//   * px holds the previous frame on entry (cleared to black on the first frame), so fading
//     effects may read it
#pragma once

#include "platform.h"
#include "config.h"
#include "fx/color.h"
#include "fx/rng.h"
#include "fx/math8.h"
#include "pal/palette.h"
#include "fx/audio.h"

struct Fx {
    Rgb* px = nullptr;
    uint16_t n = 0;
    uint32_t now = 0;           // effect clock, ms, already scaled by the speed slider
    uint16_t dt = 0;            // effect clock delta since previous frame (capped at 100)
    uint8_t speed = 128;        // 0..255: the slider mapped onto the effect's range (effects_tune.def)
    uint8_t intensity = 128;
    const Palette* pal = nullptr;
    Rng* rng = nullptr;
    const AudioFrame* audio = nullptr;   // sound from a sender; nullptr or !active = silence

    uint32_t call = 0;          // 0 on the first frame
    uint32_t step = 0;          // free scratch, zeroed at start
    uint16_t aux0 = 0, aux1 = 0;
    bool busy = false;          // set true while mid-cycle: rotation waits (bounded) for false
    bool still = false;         // set by the effect: its frame depends only on palette, intensity and LED count,
                                // so the scene stops calling it until one of those changes

    // bump allocator over the shared arena: call in the same order every frame
    template <class T> T* alloc(size_t count = 1) { return static_cast<T*>(allocBytes(sizeof(T) * count, alignof(T))); }

    // fixed-timestep helper: how many periodMs steps to run this frame (max 4)
    uint16_t steps(uint16_t periodMs);

    // shortcuts
    Rgb color(uint8_t i) const { return pal->at(i); }
    uint32_t rnd(uint32_t below) { return rng->below(below); }

    // ---- engine side (scene) ----
    void start(Rgb* buf, uint16_t count);
    void beginFrame();
    uint8_t* arena = nullptr;
    size_t arenaSize = 0;
    size_t arenaUsed = 0;
    size_t arenaPeak = 0;
    uint32_t stepAcc = 0;

private:
    void* allocBytes(size_t bytes, size_t align);
};

using EffectFn = void (*)(Fx&);

// UI metadata, WLED style: "Name@<intensity label>;<flags>"
//   intensity label empty → the page hides the intensity slider
//   flags: 'p' = uses its own colours (palette ignored), 'r' = may set busy (rotation waits)
//   then ";<tags>" for the page (see effects.def)
struct EffectDef {
    const char* id;          // PROGMEM, stable, stored in settings
    const char* meta;        // PROGMEM
    EffectFn fn;
    const char* defPal;      // PROGMEM palette id used when the page says "effect default"
    uint8_t defIntensity;    // slider value (before the range mapping)
};

// The part of the raw 0..255 speed / intensity where an effect looks good (effects_tune.def).
struct EffectTune { uint8_t sLo, sHi, iLo, iHi; };

namespace fx {
uint8_t count();
EffectDef def(uint8_t index);
int find(const char* id);
void name(uint8_t index, char* out, size_t size);   // the part of meta before '@'
bool ownPalette(uint8_t index);
EffectTune tune(uint8_t index);                     // full range 0..255 if the effect has no line
bool hasTune(uint8_t index);
uint8_t mapSpeed(uint8_t index, uint8_t slider);    // slider 0..255 → what the effect gets
uint8_t mapIntensity(uint8_t index, uint8_t slider);
}  // namespace fx

// Declarations of every effect function (generated from the registry).
#define EFFECT(id, fn, meta, pal, ix) void fn(Fx&);
#include "fx/effects.def"
#undef EFFECT
