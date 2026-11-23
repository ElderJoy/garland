# 30 — Effects, palettes and math survey for the garland firmware

Date: 2026-11-24 (Europe/Kyiv). Target: ESP8266 ESP-01S, ~80 KB RAM, 1 MB flash, no FPU, one WS2812 strip of up to ~600 LEDs, 1D only. Project licence: GPL-3.0.

## Summary

- **Licences (certain, from LICENSE files).** WLED is EUPL-1.2-or-later only since commit `e9d21823`, made 2024-10-15. Code up to tag `v0.14.4` / commit `44e28f96` is MIT. FastLED and WS2812FX are MIT. Liana and atuline/FastLED-Demos are GPL-3.0. NeoPixelBus is LGPL-3.0. Each of these can go into a GPL-3.0 firmware. EUPL Art. 5 plus its Appendix names "GPL v. 2, v. 3" as a compatible licence. **Port from WLED v0.14.4** (MIT) where you can.
- **Architecture to adopt.** Use one plain effect function per effect, a shared context (time `now`, `speed`, `intensity`, `call`, `step`, `aux0/aux1`), and a per-effect `data` buffer allocated on effect start. Render from time, not from the frame count. Use 16-entry palettes (48 B each) built from gradient stops, and 8-bit math throughout.
- **Effects.** 34 effects are curated below (§3), 27 of them new to us. The best Christmas picks: TwinkleFox, Fairy Twinkle, Candle Multi, Fire 2012, Meteor, Ripple, Pacifica, Pride 2015, Colorwaves, Starburst, Popcorn, Bouncing Balls, Tri-colour chase, Railway, Glitter overlay.
- **Palettes.** §4 lists 36 palettes with exact stop data. About 15 of them suit Christmas: RetroC9, Holly, RedGreenWhite, RedWhite, FairyLight, Snow, Ice, Jul, C9 / C9 2 / C9 New, Candy, Red Reaf, Icefire, Aurora.
- **Math.** FastLED as a math-only library costs **+1.4 to +1.7 KB flash** (measured). FastLED 3.10.3 **does not compile** on Arduino core 2.7.4. Recommendation: vendor a ~300-line MIT lib8tion subset (WLED itself did this as `fastled_slim`), with no library dependency.

---

## 1. Licensing

All verdicts below come from the LICENSE file fetched from each repo (raw.githubusercontent.com) on 2026-11-24, cross-checked with GitHub's SPDX id (`gh api repos/<r> --jq .license.spdx_id`).

| Project | Licence | Evidence | Copy into GPL-3.0? |
|---|---|---|---|
| WLED `main` (since 2024-10-15) | **EUPL-1.2 or later** | `LICENSE` line 1-2: "Licensed under the EUPL v. 1.2 or later"; SPDX `EUPL-1.2`; relicence commit `e9d21823` "Re-license the WLED project from MIT to EUPL (#4194)", 2024-10-15T22:07Z | **Yes, via EUPL Art. 5** (see below). Certain on the text; medium on the legal reading (not legal advice). |
| WLED ≤ `v0.14.4`, ≤ `v0.15.0-b6` (2024-10-14), commit `44e28f96` (parent of the relicence) | **MIT** | `v0.14.4/LICENSE`: "MIT License, Copyright (c) 2016 Christian Schwinne"; `v0.14.4/wled00/FX.cpp` header carries the full MIT text from Harm Aldick (WS2812FX) | **Yes**, keep the copyright and permission notice. **Preferred source.** |
| FastLED | MIT | `LICENSE`: "The MIT License (MIT) Copyright (c) 2013 FastLED"; SPDX `MIT` | Yes, keep the notice. Its examples (TwinkleFox, Pacifica, Pride2015, Fire2012, DemoReel100, Noise…) are in the same repo, so they are MIT too. |
| WS2812FX (kitesurfer1404) | MIT | `LICENSE`: "The MIT License (MIT) Copyright (c) 2016 Harm Aldick"; SPDX `MIT` | Yes. |
| Liana (Vasil-Pahomov), origin of our current code | GPL-3.0 | `LICENSE`: "GNU GENERAL PUBLIC LICENSE Version 3"; SPDX `GPL-3.0` | Yes, same licence. |
| atuline/FastLED-Demos (origin of WLED Plasma and others) | GPL-3.0 | SPDX `GPL-3.0` | Yes. |
| NeoPixelBus (Makuna) | LGPL-3.0 | `COPYING`: "GNU LESSER GENERAL PUBLIC LICENSE Version 3"; SPDX `LGPL-3.0` | Yes. |
| Tweaking4All LED effects | **No licence stated** | The page (https://www.tweaking4all.com/hardware/arduino/adruino-led-strip-effects/) carries no licence, only "these effects are here for you to play with" | **Re-implement from the idea; don't copy the code.** All its effects (Meteor Rain, Bouncing Balls, Fire, Halloween Eyes, Sparkle…) exist in WLED v0.14.4 under MIT. |
| Mark Kriegsman gists (TwinkleFox, ColorWaves, Pride2015) | No licence on the gist | gist.github.com/kriegsman/756ea6dcae8e30845b5a | Take the FastLED-repo copy (MIT) or the WLED v0.14.4 copy (MIT). ColorWavesWithPalettes exists only as a gist plus WLED's copy, so the risk is low but not zero. |
| cpt-city gradient palettes (source of most WLED gradients) | Per author | `ing/xmas` collection page: "Free to use, see details"; `bhw` collection page: no specific licence, only the site footer | Palettes are numeric data. WLED and FastLED ship them widely. Risk is low; credit the source name in a comment. Medium certainty. |

**EUPL → GPL-3.0 mechanism (certain on the text).** EUPL-1.2 Art. 5, "Compatibility clause" (WLED `LICENSE` line 125): "If the Licensee Distributes or Communicates Derivative Works or copies thereof based upon both the Work and another work licensed under a Compatible Licence, this Distribution or Communication can be done under the terms of this Compatible Licence." The Appendix (line 273-275) lists "GNU General Public License (GPL) v. 2, v. 3". So a GPL-3.0 firmware that includes adapted WLED-main code may be distributed as GPL-3.0. When the obligations conflict, "the obligations of the Compatible Licence shall prevail".

**Practical rules**
1. Port from `https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp` (MIT). Each ported file keeps the MIT block from that header.
2. An effect that exists only in post-2024-10-15 WLED (e.g. `Shimmer`, `Slow Transition`, the PS particle effects) is taken under EUPL → GPL-3.0. Keep "Copyright (c) 2016-present Christian Schwinne and individual WLED contributors" and note the EUPL origin.
3. Put a `THIRD_PARTY.md` (or a header block) in our repo listing each source, its licence and its notice.

---

## 2. WLED effect architecture — what it does and what to adopt

### 2.1 How WLED is shaped (certain — source read)

| Item | WLED code | Notes |
|---|---|---|
| Effect signature | `typedef void (*mode_ptr)();` (`FX.h:845`, main). Up to v0.14.4: `uint16_t mode_x(void)` returning `FRAMETIME` | Plain free functions, no classes. A registry maps id → function + metadata string. |
| Registration | `strip.addEffect(id, &mode_fn, _data_FX_MODE_X)` (`FX.h:983`) | Metadata string in PROGMEM: `"Name@Speed label,Intensity label,c1,c2,c3,o1,o2,o3;colours;palette;flags;defaults"`, e.g. `"Fire 2012@Cooling,Spark rate,,2D Blur,Boost;;!;1;pal=35,sx=64,ix=160"`. The UI is generated from it. |
| Context | `#define SEGMENT (*strip._currentSegment)`, `SEGENV` is the same object (`FX.h:102-103`), `SEGLEN` is the length | The effect reads the "current segment" global. |
| Parameters | `uint8_t speed, intensity, custom1, custom2; custom3:5; check1..3` (`FX.h:468-477`) | **Two generic 0-255 sliders** (speed, intensity) on every effect, plus up to 3 extra sliders and 3 checkboxes. |
| Runtime state | `uint32_t step; uint32_t call; uint16_t aux0, aux1; byte* data;` (`FX.h:483-487`) | `call == 0` means "first frame, initialise". `step`/`aux*` are free scratch space. |
| Per-effect buffer | `SEGENV.allocateData(len)` (`FX_fcn.cpp:147`): it zeroes the buffer on `call==0`, reuses a big enough buffer, and refuses above `MAX_SEGMENT_DATA` | ESP8266 cap: **6 KB for all segments** (`FX.h:88`). Every effect falls back to `mode_static()` if allocation fails. |
| Time base | `now = millis() + timebase` (`FX_fcn.cpp:1427`). Effects use `strip.now` | Time-based effects (TwinkleFox, Meteor, BPM, Pacifica) run at the same speed at any frame rate. |
| Frame pacing | `WLED_FPS 42` → `FRAMETIME_FIXED = 23 ms` (`FX.h:61-62`). `service()` runs every segment's effect only when `elapsed >= _frametime`, plus `MIN_FRAME_DELAY` to keep Wi-Fi alive (`FX_fcn.cpp:1421-1435`) | One global frame clock. Effects don't schedule themselves (main branch). |
| Palettes | Gradient stop arrays `{index, r, g, b, …}` ending with index 255 (`palettes.cpp`), loaded into `CRGBPalette16` (16 × CRGB = 48 B). `ColorFromPalette(pal, idx8, bri, LINEARBLEND)` interpolates between the 16 entries in 8-bit math | `Segment::color_from_palette(i, mapping, wrap, mcol, bri)` (`FX_fcn.cpp:1292`): with `mapping=true`, index = i·255/len, which stretches the palette over the strip. |
| Transitions | It runs the old and the new effect in the same frame and blends them (`FX_fcn.cpp:1455-1466`) | We already crossfade two buffers in `scene.h` (`_leds1/_leds2`). Keep our way. |

### 2.2 Why WLED stays fast on ESP8266 (certain for the mechanism; the speed claims are medium — not profiled here)
- **8-bit fixed-point math.** `sin8`/`cos8`/`beatsin8`/`scale8`/`qadd8`/`random8` are a few integer instructions each. Floats appear only in particle effects (balls, popcorn, starburst, aurora), and only per particle, not per LED.
- **Stateless or tiny state.** TwinkleFox keeps **0 B per LED**: a 16-bit PRNG is re-seeded every frame (`PRNG16 = 11337`), so each LED's clock offset and speed are re-derived. Colortwinkles keeps 1 bit per LED, Candle Multi 3 B per LED, Fire 2012 1 B per LED.
- **Frame buffer reuse.** Many effects read the previous frame (`getPixelColor`, `fade_out`, `fadeToBlackBy`) instead of keeping their own arrays.
- **Hard physical limit.** WS2812 sends 24 bits at 800 kHz = 30 µs per LED. 600 LEDs = **18 ms per `show()`**, so at most ~55 FPS before any rendering (certain — WS2812 protocol arithmetic). At 600 LEDs, a 42 FPS target leaves ~5 ms per frame for rendering. **Our design must cap the FPS (e.g. 40) and keep per-LED work to a few dozen cycles.**

### 2.3 What to adopt in our design (recommendation)

| Adopt | Why | How in our code |
|---|---|---|
| **Effect = function + metadata row** in one table | Adding an effect becomes "write one function, add one row". No class, vtable or `SetupImpl` boilerplate. | `struct Effect { const char* name; void (*fn)(Fx&); uint8_t defSpeed, defIntensity, defPalette; uint8_t flags; };` `const Effect EFFECTS[] PROGMEM = {...}` |
| **Context struct `Fx&`** passed by reference (not a global) | Testable on a host; no global state. | `struct Fx { Color* leds; uint16_t n; uint32_t now; uint8_t speed, intensity; uint32_t call, step; uint16_t aux0, aux1; uint8_t* data; size_t dataLen; const Pal16* pal; bool alloc(size_t); };` |
| **Two generic sliders** (speed, intensity) with per-effect labels and defaults | Users get consistent controls. WLED effects port 1:1. | Put the labels in the metadata string (WLED format), so the web UI needs no per-effect code. |
| **Per-effect data buffer, allocated at effect start, capped** | Replaces our shared `ledstmp` and `seq` arrays (each ~1.8 KB / 600 B at 600 LEDs) that every effect abuses. | One arena of e.g. 4 KB; `fx.alloc(n)` zeroes it on `call==0`; falls back to a static effect on failure. |
| **Time-based rendering** (`now` in ms, speed scales time) | Speed stays the same when the FPS drops (Wi-Fi, 600 LEDs). Our current `cycleFactor` float steps per frame instead. | `uint32_t t = fx.now * (speed+1) >> 8` style. |
| **16-entry palette `Pal16` + `colorFromPalette(idx8, bri, blend)`** | 48 B per palette instead of our lazy 256-entry `std::vector<Color>` cache (768 B per palette, ~10.7 KB for 14 palettes if all are touched — `palette.h:15,37-46`). It also removes the float in `getPalColor`. | Build at palette selection from PROGMEM gradient stops (§4). |
| **`call == 0` init convention** | Replaces `SetupImpl()`. | — |
| Keep our own **crossfade transition** and **auto-cycle scenes** | Already works; WLED's segment blending is overkill for one strip. | — |

Not to adopt: segments, 2D mapping, virtual strips (`nrOfVStrips`), audio-reactive effects, the particle-system framework (`FXparticleSystem`, ESP8266 supports only 1D or 2D, `FX.cpp` main lines 22-33). It is large and not needed for 1D.

---

## 3. Curated effect list (34)

Sources: WLED v0.14.4 `wled00/FX.cpp` (MIT) unless noted. Links point at the function line in that tag: `https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L<line>`. "Covered by ours" compares against our 18 animations (`code/espurna/garland/animations/*.h`, read). State is per strip of N LEDs. CPU tier per LED per frame: **L** = a few 8-bit ops; **M** = trig8 and palette lookup; **H** = noise or float per LED. The tiers are estimates (medium certainty — reasoned from the code, not profiled on hardware).

### 3.1 Twinkle / sparkle family (core Christmas look)

| # | Effect (WLED fn) | Link | Algorithm (2-3 sentences) | State | CPU / needs | Covered by ours? | Xmas |
|---|---|---|---|---|---|---|---|
| 1 | **TwinkleFox** (`twinklefox_base`, `mode_twinklefox`) — Kriegsman, also FastLED `examples/TwinkleFox` | [L2544](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L2544) | A 16-bit LCG is re-seeded every frame, so each LED gets a fixed clock offset, a speed multiplier and a "salt". Each LED's own clock drives a fast up/down brightness triangle; a slow cycle picks its palette hue and whether it twinkles at all (density = intensity). Fading LEDs "cool" toward red, like incandescent bulbs. | **0 B** (2 B of globals) | M: `sin8` + palette per LED, all integer | No. Stars is random spawn with state; TwinkleFox is denser, smoother and deterministic | ★★★ best single effect |
| 2 | Twinklecat (`mode_twinklecat`) | [L2611](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L2611) | TwinkleFox variant: an LED turns on instantly and then fades (`bright = 255 - ph`). | 0 B | M | No | ★★ |
| 3 | **Fairy Twinkle** (`mode_fairytwinkle`) | [L1489](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L1489) | Every LED is a "flasher" with its own on/off timer. Most LEDs are on most of the time, and short random dark blinks mimic old fairy lights. | `Flasher` {u16,u8,bool} ≈ **4 B per LED** (2.4 KB at 600) | L | No | ★★★ classic tree lights |
| 4 | Fairy (`mode_fairy`) | [L1411](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L1411) | Same flasher logic over zones (6 flashers per zone), over a slowly cycling palette background. | 4 B × flashers | L | No | ★★ |
| 5 | Twinkleup (`mode_twinkleup`, A. Tuline) | [L3983](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3983) | `random16_set_seed(535)` every frame gives each LED a fixed random phase; brightness = `sin8(phase + t)`. Intensity sets the share of lit LEDs; the colour drifts along the palette. | **0 B** | M | Partly Stars | ★★ |
| 6 | Colortwinkles (`mode_colortwinkle`) | [L2193](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L2193) | A random dark LED is seeded with a dim palette colour and its "fading up" bit set. It brightens until a channel hits 255, then fades down. | **1 bit per LED** | L | **Yes — our Stars** (same idea). Skip, or use as Stars' cheaper rewrite | — |
| 7 | **Glitter** overlay (`glitter_base`, `mode_glitter`) — FastLED DemoReel100 `addGlitter` | [L3025](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3025) | With probability intensity/256 per frame, one random LED is set to white over any background. | 0 B | L | Partly (`flashRandomLeds` in Glow) | ★★★ make it a **global overlay toggle** for every effect |
| 8 | Sparkle / Sparkle Dark / Sparkle+ (`mode_sparkle`, `mode_flash_sparkle`, `mode_hyper_sparkle`) — WS2812FX | [L676](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L676) | Solid background; 1 (or many, for Sparkle+) random LEDs flash white or black for one frame ("snow sparkle"). | 0 B | L | Partly (Sparkr) | ★★ "snow sparkle" |
| 9 | Dissolve (`dissolve`) | [L606](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L606) | Randomly turns LEDs on with colour until full, then randomly off. | 1 bit–1 B per LED | L | **Yes — Sparkr / Assemble**. Skip | — |

### 3.2 Fire and candle

| # | Effect | Link | Algorithm | State | CPU | Covered? | Xmas |
|---|---|---|---|---|---|---|---|
| 10 | **Fire 2012** (`mode_fire_2012`) — Kriegsman, FastLED `examples/Fire2012WithPalette` | [L1978](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L1978) | A heat array: each cell cools by a random amount (speed = cooling), heat drifts up with `heat[k]=(heat[k-1]+2·heat[k-2])/3`, and random sparks ignite at the base (intensity = spark rate). Heat maps to a palette (Heat/Fire). Best on short runs, or mirrored from both ends / several "logs" on a 600-LED garland. | **1 B per LED** | L | No | ★★ fireplace |
| 11 | **Candle Multi** (`candle(true)`) | [L3122](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3122) | Each LED walks its brightness toward a random target in `fadeStep` increments, then picks a new target; intensity sets the flicker depth, speed the rate. Single-candle mode drives the whole strip with one walker. | **3 B per LED** (multi), 0 B (single) | L | No | ★★★ warm "real candles" with FairyLight palette |
| 12 | Fire Flicker (`mode_fire_flicker`) — WS2812FX | [L1288](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L1288) | Each LED gets the base colour minus a random amount every frame. | 0 B | L | No | ★ |

### 3.3 Movers (dots, comets, physics)

| # | Effect | Link | Algorithm | State | CPU | Covered? | Xmas |
|---|---|---|---|---|---|---|---|
| 13 | **Meteor** (`mode_meteor`, `mode_meteor_smooth`) — Tweaking4All "Meteor Rain" idea | [L2272](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L2272) | A head of 5 % of the strip moves with time; every LED's trail value decays by a random factor (162-253/256), so the tail sparkles and breaks up. Trail values index the palette. | **1 B per LED** | L-M | Partly **Comets / Waves-Comets** (smooth tails). Meteor's random decaying tail looks different | ★★ |
| 14 | **Sinelon** (+ Dual, Rainbow) — FastLED DemoReel100 | [L2960](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L2960) | One dot sweeps back and forth at `beatsin16(speed)` and leaves a fading trail (`fade_out(intensity)`); gaps between frames are filled. | 2 B | L | No | ★★ |
| 15 | **Juggle** — DemoReel100 | [L1913](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L1913) | Eight coloured dots on different `beatsin88` frequencies weave in and out of sync, OR-ed over a fading trail. | 0 B | L | No | ★★ |
| 16 | Larson Scanner / Dual (Cylon/KITT) — WS2812FX | [L1165](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L1165) | A dot bounces end to end with a fading trail; dual mode runs a mirrored second dot. | 0 B | L | Partly Sinelon | ★ |
| 17 | **Bouncing Balls** — Danny Wilson / Tweaking4All | [L2786](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L2786) | Each ball follows `h = (½·g·t + v₀)·t`; on impact it loses energy (0.9 damping) and gets a random new kick when almost stopped. Up to 16 balls, coloured from the palette. | 16 × 16 B = 256 B | **float per ball** (16 balls × few ops = fine) | No | ★★ |
| 18 | **Popcorn** — WS2812FX `custom/Popcorn.h` | [L3058](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3058) | Kernels "pop" at random with `v = √(2·g·h)` toward a random peak, rise and fall under gravity; up to 21 kernels. | 21 × 16 B ≈ 340 B | float per kernel, 1 `sqrtf` per pop | Partly Fountain (fountain = particles spraying) | ★★ |
| 19 | Drip | [L3485](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3485) | A drop swells at the top, falls under gravity, splashes into bouncing sparks; 1-4 drops. | 4 × 16 B | float per drop | No | ★ icicle-ish (with Ice palette) |
| 20 | Dancing Shadows | [L4153](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L4153) | Several "spotlights" of random width and type (soft or hard edge) slide at random speeds and blend. | `Spotlight` ~16 B × up to 24 | float speed per spot | Partly Dolphins | ★ |
| 21 | Rolling Balls (pjhatch) | [L2869](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L2869) | Balls travel at constant speed, reflect off the ends and optionally collide elastically by mass. | 16 × 16 B | float, O(n²) collisions over 16 balls | Partly Comets | ★ |

### 3.4 Smooth fields (whole-strip colour motion)

| # | Effect | Link | Algorithm | State | CPU | Covered? | Xmas |
|---|---|---|---|---|---|---|---|
| 22 | **Pride 2015** — Kriegsman, FastLED `examples/Pride2015` | [L1873](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L1873) | Hue and brightness waves whose frequencies are slowly modulated by five `beatsin88` oscillators give an endlessly non-repeating rainbow flow. The new frame is blended 25 % into the old. | 6 B (step, aux0) | M: `sin16` + HSV→RGB per LED | Partly RandRun / Waves (rainbow). Pride's motion is unique | ★★ (rainbow) |
| 23 | **Colorwaves** — Kriegsman ColorWavesWithPalettes | [L2036](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L2036) | Same engine as Pride but walks a palette back and forth (triangle) instead of HSV; intensity = hue spread. | 6 B | M | Partly Waves-LongWaves | ★★★ with Xmas palettes |
| 24 | **Pacifica** — Kriegsman/FastLED `examples/Pacifica` | [L3811](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3811) | Four layers of palette waves at different speeds and scales are added together; bright crests are whitened ("whitecaps"). Three built-in ocean palettes. | 8 B | **M-H: 4 × (2 `sin16` + palette) per LED** — heaviest of the fields; check the FPS at 600 LEDs | No | ★★ calm/winter (blue-white) |
| 25 | Lake | [L2248](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L2248) | Index = `cos8` plus `cubicwave8` of position plus slow `beatsin8` phases; dims below a moving threshold, which gives glints on water. | 0 B | M | No | ★ |
| 26 | Plasma — atuline FastLED-Demos (GPL-3.0) | [L3663](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3663) | Two cosine and cubic waves with `beatsin8` phase drift are summed into a palette index; brightness dips with a third beat. | 2 B | M | No | ★★ |
| 27 | **Noise Pal** (`mode_noisepal`) / Noise 1-4 / Fill Noise | [L3999](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3999) | `inoise8(i·scale, t)` per LED gives smooth, organic colour clouds; Noise Pal also cross-fades between two random palettes. | ~100 B (two Pal16) | **H: 1 `inoise8` per LED** (permutation table 256 B flash, integer only) | Partly RandCyc (random, not spatially smooth) | ★★ |
| 28 | Aurora (`mode_aurora`) | [L4547](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L4547) | Up to ~9 "waves" of random width, speed and lifetime drift and fade in/out over a dim background; colour from palette (default Aurora). | `AuroraWave` ~32 B × ≤ 9 waves (ESP8266) | **float per LED per wave** (`getColorForLED`): M-H | No | ★★ northern lights |
| 29 | BPM — DemoReel100 | [L2080](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L2080) | Palette stripes scroll while the brightness pulses at `beatsin8(speed)`. | 0 B | L | Partly Waves | ★ |
| 30 | Breathe / Heartbeat | Breathe [L336](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L336), Heartbeat [L3742](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3742) | Breathe is a whole-strip sine brightness pulse. Heartbeat has a double beat ("lub-dub") at 40-72 BPM with exponential decay. | 0-4 B | L | Breathe ≈ **Glow** (skip). Heartbeat new | ★ |

### 3.5 Events and Christmas classics

| # | Effect | Link | Algorithm | State | CPU | Covered? | Xmas |
|---|---|---|---|---|---|---|---|
| 31 | **Ripple** | [L2397](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L2397) | At random positions a drop spawns two wavefronts that run outward with a 4-pixel `cubicwave8` profile and fade with age; up to N/4 ripples (56 max on ESP8266). | 4 B × ripples (≤ 224 B) | L | Partly **Spread** (spots that widen); Ripple's two-front wave is distinct | ★★ |
| 32 | **Fireworks Starburst** (`mode_starburst`) | [L3231](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3231) | A star appears at a random spot, flashes white, and 3-8 mirrored fragments fly outward and decelerate while the colour fades through the palette. | `star` 52 B × ≤ 19 | float per fragment | **Partly Salut** (one shot → sparks). Starburst has several at once and a white flash. Keep one, or both as variants | ★★ New Year |
| 33 | Fireworks 1D (`mode_exploding_fireworks`, anirama.com idea) | [L3350](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3350) | A flare rises from one end with gravity, explodes at its apex into sparks that fall and cool white → colour → red. | 16 B × ≤ 85 sparks | float per spark + blur | Partly Salut / Fountain | ★★ New Year |
| 34 | **Tri-colour chase / Solid Pattern Tri / Theater / Railway** (`mode_tricolor_chase`, `mode_tri_static_pattern`, `mode_theater_chase`, `mode_railway`) — WS2812FX | Chase3 [L1560](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L1560), Theater [L489](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L489), Railway [L2350](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L2350) | Repeating blocks of 2-3 colours step along (chase), stand still (pattern), or every other LED cross-fades between two palette ends (Railway). With RedGreenWhite or C9 palettes this is the "store-window" look. | 0-4 B | L | Partly Waves-ShortWaves (clean colours) | ★★★ (cheap, iconic) |

Also worth noting (not in the 34): **Halloween Eyes** ([L2619](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L2619), pairs of "eyes" fade in and out at random spots, 0 B — good as a seasonal extra). **Lightning** ([L1827](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L1827)). **Sunrise** ([L3891](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3891), a slow wake-up light). **Perlin Move** ([L4616](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L4616)). **Flow** ([L4062](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L4062)). **Blends** ([L4294](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L4294)). **Rain** ([L1251](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L1251)). **Phased** ([L3971](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3971)). **Sinewave** ([L4040](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L4040)). WS2812FX's `src/custom/` folder also ships `TwinkleFox.h`, `Popcorn.h`, `Heartbeat.h`, `MultiComet.h`, `Fillerup.h`, `RainbowFireworks.h`, `BlockDissolve.h`, `TriFade.h`, `DualLarson.h`, `Oscillate.h`, `RandomChase.h` (MIT; listed via `gh api repos/kitesurfer1404/WS2812FX/contents/src/custom`). WLED already absorbed most of them.

### 3.6 Our 18 vs the list (duplicates to avoid)

| Ours | Closest external | Verdict |
|---|---|---|
| Stars | Colortwinkles, Twinkleup | Duplicate of Colortwinkles. Add TwinkleFox and Twinkleup anyway (they look different). |
| Glow | Breathe, Fade, Dynamic Smooth | Skip Breathe and Fade. |
| Sparkr, Assemble | Dissolve | Skip Dissolve. |
| PixieDust | Color Wipe / Sweep | Skip Wipe. |
| Comets, Waves-Comets | Multi Comet, Lighthouse, Meteor | Skip Multi Comet. Add Meteor (different texture). |
| RandRun | Running Random / "Stream" | Skip Stream. |
| Waves Long/Short | Running Lights, Palette scroll, Colorwaves | Skip Running Lights. Colorwaves adds modulated motion. |
| Salut | Starburst, Fireworks 1D | Partial. Port Starburst as "Salut 2", or fold its white flash into Salut. |
| Fountain | Popcorn, Fireworks 1D | Partial. Popcorn has a different rhythm; keep both. |
| Spread | Ripple, Spots | Partial. Add Ripple. |
| Dolphins, Fly, RandCyc, Start, CrossWaves | — | Unique; keep. |

**Suggested first batch (15, ordered by value / effort):** TwinkleFox, Fairy Twinkle, Glitter overlay, Candle Multi, Tri-colour chase + Railway, Colorwaves, Pride 2015, Meteor, Sinelon, Juggle, Ripple, Fire 2012, Popcorn, Bouncing Balls, Pacifica. Second batch: Twinkleup, Twinklecat, Noise Pal, Plasma, Lake, Aurora, Starburst, Fireworks 1D, Drip, Heartbeat, Larson, Dancing Shadows, BPM, Halloween Eyes.

Memory check for the first batch at 600 LEDs (from the State column): the largest buffer is Fairy Twinkle at 2.4 KB, then Candle Multi at 1.8 KB and Fire/Meteor at 600 B. A **4 KB shared effect arena** covers all of them (certain — arithmetic on the struct sizes above).

---

## 4. Palettes (exact data)

### 4.1 Format
A WLED / FastLED gradient palette is a PROGMEM byte array of 4-byte stops `{index 0-255, R, G, B}`. It starts at index 0 and ends at index 255. FastLED's `CRGBPalette16(gp)` (WLED `loadDynamicGradPalette`) samples it into 16 RGB entries. A `TProgmemRGBPalette16` is 16 × `0xRRGGBB` directly. Neither form ever needs floats.

**Gamma note (certain, from the file headers).** The WLED v0.14.4 gradients below say "converted for FastLED with gammas (2.6, 2.2, 2.5)". The values are pre-darkened for direct output with no extra gamma. WLED main has re-graded them to match a global gamma of 2.2 (`palettes.cpp` header). For example, `ib_jul01` in main is `0,226,6,12, 94,26,96,78, 132,130,189,94, 255,177,3,9`, but v0.14.4 has `0,194,1,1, 94,1,29,18, 132,57,131,28, 255,113,1,1`. **Pick one convention.** If our firmware applies no per-channel gamma, use the v0.14.4 data below (MIT, too). If we add a global gamma of 2.2, take the main-branch values.

### 4.2 Christmas palettes — FastLED TwinkleFox example (MIT, `FastLED/examples/TwinkleFox/TwinkleFox.ino`, identical to the Kriegsman gist; `CRGB::Gray = 0x808080`, `CRGB::FairyLight = 0xFFE42D`, `Red=0xFF0000`, `Green=0x008000`, `Blue=0x0000FF` from `src/fl/gfx/crgb.h`)

| Name | 16 entries | Xmas |
|---|---|---|
| RedGreenWhite_p | Red ×10, Gray ×2, Green ×4 | ★★★ |
| Holly_p | `0x00580c` ×15, `0xB00402` ×1 | ★★★ |
| RedWhite_p | Red ×4, Gray ×4, Red ×4, Gray ×4 (candy cane) | ★★★ |
| BlueWhite_p | Blue ×13, Gray ×3 | ★★ |
| FairyLight_p | FL, FL, FL, FL, HALF, HALF, FL, FL, QUARTER, QUARTER, FL ×6 — `FL=0xFFE42D`, `HALF=(FL&0xFEFEFE)/2=0x7F7216`, `QUARTER=(FL&0xFCFCFC)/4=0x3F390B` | ★★★ warm white |
| Snow_p | `0x304048` ×15, `0xE0F0FF` ×1 | ★★★ |
| RetroC9_p | `B80400, 902C02, B80400, 902C02, 902C02, B80400, 902C02, B80400, 046002 ×4, 070758 ×3, 606820` | ★★★ |
| Ice_p | `0C1040` ×12, `182080` ×3, `5080C0` ×1 | ★★ |

### 4.3 FastLED built-ins (MIT, `src/colorpalettes.cpp.hpp`)
- PartyColors_p: `5500AB 84007C B5004B E5001B E81700 B84700 AB7700 ABAB00 AB5500 DD2200 F2000E C2003E 8F0071 5F00A1 2F00D0 0007F9` (we already have "Party" with the same first 8 values).
- HeatColors_p: `000000 330000 660000 990000 CC0000 FF0000 FF3300 FF6600 FF9900 FFCC00 FFFF00 FFFF33 FFFF66 FFFF99 FFFFCC FFFFFF` (for Fire 2012).
- RainbowStripeColors_p: `FF0000 000000 AB5500 000000 ABAB00 000000 00FF00 000000 00AB55 000000 0000FF 000000 5500AB 000000 AB0055 000000`.
- Cloud, Lava, Ocean, Forest use CRGB names (file lines 27-110); take them from that file when needed.

### 4.4 WLED v0.14.4 gradient palettes (MIT; `https://github.com/wled/WLED/blob/v0.14.4/wled00/palettes.h`; stops = `index, R, G, B`; original cpt-city source in the WLED comment)

| WLED name | Array | Stops (exact) | Xmas |
|---|---|---|---|
| Jul | `ib_jul01_gp` (cpt-city ing/xmas) | `0,194,1,1, 94,1,29,18, 132,57,131,28, 255,113,1,1` | ★★★ red-green |
| C9 | `C9_gp` | `0,184,4,0, 60,184,4,0, 65,144,44,2, 125,144,44,2, 130,4,96,2, 190,4,96,2, 195,7,7,88, 255,7,7,88` | ★★★ |
| C9 2 | `C9_2_gp` | `0,6,126,2, 45,6,126,2, 45,4,30,114, 90,4,30,114, 90,255,5,0, 135,255,5,0, 135,196,57,2, 180,196,57,2, 180,137,85,2, 255,137,85,2` | ★★★ |
| C9 New | `C9_new_gp` | `0,255,5,0, 60,255,5,0, 60,196,57,2, 120,196,57,2, 120,6,126,2, 180,6,126,2, 180,4,30,114, 255,4,30,114` | ★★★ |
| Candy | `candy_gp` (bhw1_04) | `0,229,227,1, 15,227,101,3, 142,40,1,80, 198,17,1,79, 255,0,0,45` | ★★ |
| Candy2 | `candy2_gp` | `0,39,33,34, 25,4,6,15, 48,49,29,22, 73,224,173,1, 89,177,35,5, 130,4,6,15, 163,255,114,6, 186,224,173,1, 211,39,33,34, 255,1,1,1` | ★★ gold |
| Red Reaf | `red_reaf_gp` (bhw1_w00t) | `0,3,13,43, 104,78,141,240, 188,255,0,0, 255,28,1,1` | ★★ |
| Pink Candy | `pink_candy_gp` | `0,255,255,255, 45,7,12,255, 112,227,1,127, 112,227,1,127, 140,255,255,255, 155,227,1,127, 196,45,1,99, 255,255,255,255` | ★ |
| Fairy Reaf | `fairy_reaf_gp` (bhw1_06) | `0,184,1,128, 160,1,193,182, 219,153,227,190, 255,255,255,255` | ★★ |
| Icefire | `fierce_ice_gp` | `0,0,0,0, 59,0,9,45, 119,0,38,255, 149,3,100,255, 180,23,199,255, 217,100,235,255, 255,255,255,255` | ★★★ ice |
| Fire | `lava_gp` | `0,0,0,0, 46,18,0,0, 96,113,0,0, 108,142,3,1, 119,175,17,1, 146,213,44,2, 174,255,82,4, 188,255,115,4, 202,255,156,4, 218,255,203,4, 234,255,255,4, 244,255,255,71, 255,255,255,255` | ★★ fireplace |
| Aurora | `Aurora_gp` | `0,1,5,45, 64,0,200,23, 128,0,255,0, 170,0,243,45, 200,0,135,7, 255,1,5,45` | ★★ |
| Aurora 2 | `Aurora2_gp` | `0,17,177,13, 64,121,242,5, 128,25,173,121, 192,250,77,127, 255,171,101,221` | ★ |
| Atlantica | `Atlantica_gp` | `0,0,28,112, 50,32,96,255, 100,0,243,45, 150,12,95,82, 200,25,190,95, 255,40,170,80` | ★ |
| Semi Blue | `semi_blue_gp` | `0,0,0,0, 12,1,1,3, 53,8,1,22, 80,4,6,89, 119,2,25,216, 145,7,10,99, 186,15,2,31, 233,2,1,5, 255,0,0,0` | ★★ night |
| Lite Light | `lite_light_gp` | `0,0,0,0, 9,1,1,1, 40,5,5,6, 66,5,5,6, 101,10,1,12, 255,0,0,0` | — (very dim) |
| Red Flash | `red_flash_gp` | `0,0,0,0, 99,227,1,1, 130,249,199,95, 155,227,1,1, 255,0,0,0` | ★★ |
| Blink Red | `blink_red_gp` | `0,1,1,1, 43,4,1,11, 76,10,1,3, 109,161,4,29, 127,255,86,123, 165,125,16,160, 204,35,13,223, 255,18,2,18` | ★ |
| Red Shift | `red_shift_gp` | `0,31,1,27, 45,34,1,16, 99,137,5,9, 132,213,128,10, 175,199,22,1, 201,199,9,6, 255,1,0,1` | ★ |
| Red Tide | `red_tide_gp` | `0,247,5,0, 28,255,67,1, 43,234,88,11, 58,234,176,51, 84,229,28,1, 114,113,12,1, 140,255,225,44, 168,113,12,1, 196,244,209,88, 216,255,28,1, 255,53,1,1` | ★★ warm |
| Departure | `departure_gp` | `0,8,3,0, 42,23,7,0, 63,75,38,6, 84,169,99,38, 106,213,169,119, 116,255,255,255, 138,135,255,138, 148,22,255,24, 170,0,255,0, 191,0,136,0, 212,0,55,0, 255,0,55,0` | ★ |
| Tiamat | `Tiamat_gp` | `0,1,2,14, 33,2,5,35, 100,13,135,92, 120,43,255,193, 140,247,7,249, 160,193,17,208, 180,39,255,154, 200,4,213,236, 220,39,252,135, 240,193,213,253, 255,255,249,255` | ★ |
| April Night | `April_Night_gp` | `0,1,5,45, 10,1,5,45, 25,5,169,175, 40,1,5,45, 61,1,5,45, 76,45,175,31, 91,1,5,45, 112,1,5,45, 127,249,150,5, 143,1,5,45, 162,1,5,45, 178,255,92,0, 193,1,5,45, 214,1,5,45, 229,223,45,72, 244,1,5,45, 255,1,5,45` | ★★ coloured dots on night blue |
| Orangery | `Orangery_gp` | `0,255,95,23, 30,255,82,0, 60,223,13,8, 90,144,44,2, 120,255,110,17, 150,255,69,0, 180,158,13,11, 210,241,82,17, 255,213,37,4` | ★★ warm |
| Sakura | `Sakura_gp` | `0,196,19,10, 65,255,69,45, 130,223,45,72, 195,255,82,103, 255,223,13,17` | ★ |
| Temperature | `temperature_gp` | `0,1,27,105, 14,1,40,127, 28,1,70,168, 42,1,92,197, 56,1,119,221, 70,3,130,151, 84,23,156,149, 99,67,182,112, 113,121,201,52, 127,142,203,11, 141,224,223,1, 155,252,187,2, 170,247,147,1, 184,237,87,1, 198,229,43,1, 226,171,2,2, 240,80,3,3, 255,80,3,3` | ★ |
| Retro Clown | `retro_clown_gp` | `0,227,101,3, 117,194,18,19, 255,92,8,192` | ★ |
| Toxy Reaf | `toxy_reaf_gp` | `0,1,221,53, 255,73,3,178` | ★ |
| Aqua Flash | `aqua_flash_gp` | `0,0,0,0, 66,57,227,233, 96,255,255,8, 124,255,255,255, 153,255,255,8, 188,57,227,233, 255,0,0,0` | ★ |
| Yelblu Hot | `yelblu_hot_gp` | `0,4,2,9, 58,16,0,47, 122,24,0,16, 158,144,9,1, 183,179,45,1, 219,220,114,2, 255,234,237,1` | ★ |
| Sunset | `Sunset_Real_gp` | `0,120,0,0, 22,179,22,0, 51,255,104,0, 85,167,22,18, 135,100,0,103, 198,16,0,130, 255,0,0,160` | ★ |
| Breeze | `es_ocean_breeze_036_gp` | `0,1,6,7, 89,1,99,111, 153,144,209,255, 255,0,73,82` | ★ winter |
| Rewhi | `ib15_gp` | `0,113,91,147, 72,157,88,78, 89,208,85,33, 107,255,29,11, 141,137,31,39, 255,59,33,89` | ★ |
| Red & Blue | `rgi_15_gp` | `0,4,1,70, 31,55,1,30, 63,255,4,7, 95,59,2,29, 127,11,3,50, 159,39,8,60, 191,112,19,40, 223,78,11,39, 255,29,8,59` | ★ |
| Magenta | `BlacK_Blue_Magenta_White_gp` | `0,0,0,0, 42,0,0,45, 84,0,0,255, 127,42,0,255, 170,255,0,255, 212,255,55,255, 255,255,255,255` | ★ |

Pacifica's three built-in palettes (16 entries, MIT, in `mode_pacifica`, [L3811](https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp#L3811)) are needed only by Pacifica.

**Further source.** cpt-city `ing/xmas` holds 24 Christmas gradients, `ib_jul01` to `ib_jul24` (https://phillips.shef.ac.uk/pub/cpt-city/ing/xmas/, marked "Free to use"). Only `ib_jul01` is in WLED. Convert more with the same 4-byte format if wanted.

**Recommended palette set** (replacing or extending our 14 palettes in `garland.cpp:109-147`): add RetroC9, RedGreenWhite, Holly, RedWhite, FairyLight, Snow, Ice, BlueWhite, Jul, C9 New, Candy, Icefire, Fire (lava), Heat, Red Tide, Aurora, Semi Blue, April Night, Orangery, Pacifica. Keep ours: Rainbow, Party, Pastel, Winter, Greens, Autumn, Sun, Lime, Gaang, Summer, RGB, Blue. That makes ~32 palettes at 48 B RAM each **only for the active one**; the stops stay in flash.

---

## 5. Math helpers: vendor vs depend on FastLED

### 5.1 Measured flash/RAM cost (certain — built here on 2026-11-24)
Test sketch: 300 LEDs. Per LED: `inoise8`, `beatsin8`, `sin8`, `scale8`, `qadd8`, `random8`, `random16`, `ColorFromPalette(PartyColors_p)`. Output through Adafruit NeoPixel 1.12.3, except where noted. Board `esp01_1m`, `-Os`. Project: `/tmp/claude-1000/-home-dmitry-dev-my-proj-espurna/0776a744-bb72-47ed-be35-b1ae4cbfdc51/scratchpad/flsize/` (temporary).

| PlatformIO platform (Arduino core) | Variant | Flash (B) | Static RAM (B) | Δ flash vs baseline | Δ RAM |
|---|---|---|---|---|---|
| espressif8266@2.6.3 (core 2.7.4, GCC 4.8 — what ESPurna uses) | baseline, NeoPixel only | 258 060 | 26 820 | — | — |
| same | + FastLED 3.6.0 math | 259 516 | 27 172 | **+1 456** | +352 |
| same | + FastLED 3.10.3 math | **compile error** (`fl/variant.h:11: requested alignment is not an integer constant`) | — | — | — |
| espressif8266@4.2.1 (core 3.1.2, GCC 10) | baseline | 262 035 | 28 108 | — | — |
| same | + FastLED 3.10.3 math | 263 723 | 28 124 | **+1 688** | +16 |
| same | + FastLED 3.6.0 math | 263 471 | 28 456 | +1 436 | +348 |
| same | FastLED 3.10.3 as driver too (no NeoPixel, `CRGB leds[300]` static) | 265 239 | 29 268 | +3 204 | +1 160 (900 B of it is the LED array NeoPixel puts on the heap) |

What this means:
- The math alone is cheap: **~1.5 KB of flash** out of a 1 MB chip.
- FastLED ≥ 3.10 needs core 3.x. On the old core it fails (certain — compile log above). FastLED 3.7.8 also failed on core 2.7.4 (`chipsets.h:88` static_assert syntax).
- FastLED is a moving target: 3.10.x moved `lib8tion` into `fl/math/lib8tion/` with legacy forwarding headers (`src/lib8tion/trig8.h` is now a 3-line redirect). FastLED's README links ESP32 core issues, and ESPHome docs note FastLED problems on the ESP8266 Arduino 3 core for **output**, recommending NeoPixelBus instead. Output is not the question for math-only use.

### 5.2 Options

| | Option | Cost | Risk |
|---|---|---|---|
| A | Depend on FastLED (math only), keep NeoPixel/NeoPixelBus for output | +1.5 KB flash; pins one FastLED version; tied to the core version (3.10 needs core 3.x) | Upstream churn (namespace move in 3.10); a big dependency for ~15 functions |
| B | **Vendor a lib8tion subset (MIT) into `src/fx/math8.h`** | ~300 lines, ~1 KB flash; no dependency | We own ~300 lines of very stable code. WLED did exactly this (`wled00/src/dependencies/fastled_slim/fastled_slim.h`, included at `palettes.cpp:2`) |
| C | Write our own from scratch | Same size as B | Re-deriving tested code; risk of subtle differences, so ported effects look different |

**Recommendation: B** (high certainty that it works — WLED main runs this way on ESP8266). It keeps ports from WLED and FastLED source-compatible.

### 5.3 Subset to vendor (from FastLED `lib8tion` + `noise.cpp` + `colorutils`, MIT)
- Saturating / scaling: `qadd8`, `qsub8`, `qmul8`, `scale8`, `scale8_video`, `nscale8x3`, `scale16`, `scale16by8`, `lerp8by8`, `lerp16by16`, `map8`.
- Waves: `sin8`, `cos8` (16-byte table `b_m16_interleave`), `sin16`, `cos16`, `triwave8`, `quadwave8`, `cubicwave8`, `ease8InOutQuad`.
- Beats (time-based): `beat8/16/88`, `beatsin8/16/88` (take `now` as a parameter instead of calling `millis()`, so effects stay testable).
- Random: `random8()`, `random8(n)`, `random8(a,b)`, `random16()`, `random16(n)`, `random16_set_seed` (LCG `seed = seed*2053 + 13849`; TwinkleFox and Twinkleup rely on re-seeding). Keep `secureRandom` only for seeding.
- Noise: `inoise8(x)`, `inoise8(x,y)`, `inoise16(x,y)`, `inoise8_raw` + the 256-byte permutation table `p[]` (PROGMEM). This is the only heavy piece.
- Colour: `CRGB`-like `Color` with `nscale8`, `fadeToBlackBy`, `+=` saturating, `getAverageLight`; `hsv2rgb_rainbow` (for Pride/Juggle); `Pal16` + `colorFromPalette(pal, idx, bri, blend)`; `loadGradient(PGM stops) → Pal16`; `blend(a,b,amt)`; `blur1d(leds, n, amount)`.

---

## 6. Proposed effect contract (for the next design doc)

```cpp
// fx.h — one effect = one function + one table row
struct Fx {
  Color*      leds;   uint16_t n;
  uint32_t    now;                        // ms, monotonic, speed-independent
  uint8_t     speed, intensity;           // 0..255 generic sliders
  uint8_t     c1, c2;                     // optional extra sliders
  uint32_t    call;                       // 0 on first frame
  uint32_t    step; uint16_t aux0, aux1;  // scratch
  uint8_t*    data; uint16_t dataLen;     // per-effect buffer
  const Pal16* pal;
  bool alloc(uint16_t len);               // zeroed when call==0; false → caller falls back
};
using FxFn = void (*)(Fx&);
struct FxInfo { const char* meta; FxFn fn; };   // meta = WLED-style "Name@Speed,Intensity;;!;;sx=64,ix=128"
extern const FxInfo FX_TABLE[] PROGMEM;
```

Adding an effect means writing `void fx_twinklefox(Fx& f) {...}` in `fx/twinklefox.cpp` and adding one row `{ PSTR("TwinkleFox@!,Twinkle rate;;!;;sx=128,ix=160"), fx_twinklefox }`. Our 18 class-based animations can be wrapped with one adapter function each, while they migrate.

---

## 7. Sources (all fetched 2026-11-24)

- WLED LICENSE (main): https://github.com/wled/WLED/blob/main/LICENSE ; relicence commit: https://github.com/wled/WLED/commit/e9d21823 (2024-10-15, "Re-license the WLED project from MIT to EUPL (#4194)")
- WLED v0.14.4 LICENSE (MIT): https://github.com/wled/WLED/blob/v0.14.4/LICENSE
- WLED v0.14.4 effects: https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp ; palettes: https://github.com/wled/WLED/blob/v0.14.4/wled00/palettes.h
- WLED main architecture: https://github.com/wled/WLED/blob/main/wled00/FX.h (lines 61-106, 455-500, 845, 983), https://github.com/wled/WLED/blob/main/wled00/FX_fcn.cpp (lines 147-185, 1292-1312, 1421-1470), https://github.com/wled/WLED/blob/main/wled00/palettes.cpp
- WLED release dates: `gh api repos/wled/WLED/releases` (v0.15.0-b6 2024-10-14, v0.15.0 2024-12-10, v16.0.0 2026-05-03)
- FastLED LICENSE: https://github.com/FastLED/FastLED/blob/master/LICENSE ; palettes: https://github.com/FastLED/FastLED/blob/master/src/colorpalettes.cpp.hpp ; colour names: https://github.com/FastLED/FastLED/blob/master/src/fl/gfx/crgb.h ; TwinkleFox: https://github.com/FastLED/FastLED/blob/master/examples/TwinkleFox/TwinkleFox.ino ; library.json (3.10.10, platforms include espressif8266)
- Kriegsman TwinkleFox gist: https://gist.github.com/kriegsman/756ea6dcae8e30845b5a ; ColorWaves gist: https://gist.github.com/kriegsman/8281905786e8b2632aeb
- WS2812FX LICENSE: https://github.com/kitesurfer1404/WS2812FX/blob/master/LICENSE ; custom effects: https://github.com/kitesurfer1404/WS2812FX/tree/master/src/custom
- Liana LICENSE: https://github.com/Vasil-Pahomov/Liana/blob/master/LICENSE
- NeoPixelBus COPYING: https://github.com/Makuna/NeoPixelBus/blob/master/COPYING
- atuline/FastLED-Demos (GPL-3.0): https://github.com/atuline/FastLED-Demos
- Tweaking4All effects (no licence): https://www.tweaking4all.com/hardware/arduino/adruino-led-strip-effects/
- cpt-city: https://phillips.shef.ac.uk/pub/cpt-city/ing/xmas/ , https://phillips.shef.ac.uk/pub/cpt-city/bhw/
- ESPHome FastLED note (ESP8266 Arduino 3): https://esphome.io/components/light/fastled/
- Our code read: `/home/dmitry/dev/my/proj/espurna/code/espurna/garland/{anim.h,palette.h,scene.h,animations/*.h}`, `/home/dmitry/dev/my/proj/espurna/code/espurna/garland.cpp:109-150`
