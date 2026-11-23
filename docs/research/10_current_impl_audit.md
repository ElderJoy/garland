# 10 — Audit of the current ESPurna garland implementation

## Summary

- **What it is:** an ESPurna module that drives a WS2812 strip with 18 animation objects, 14 named palettes plus a one-colour palette, a 1 s wall-clock cross-fade, and an exponential brightness curve. The LED count is fixed at compile time (default 60).
- **Main finding:** animation speed is counted in main-loop iterations, not milliseconds. One iteration is at least 10 ms (the ESPurna loop delay). The same speed setting therefore runs about 1.8x slower on 600 LEDs than on 60 LEDs, because sending 600 LEDs takes 18 ms per frame.
- **Breaks above 256 LEDs (certain):** Assemble, Sparkr, Stars and Fly. Each one stores an LED index in a `byte`.
- **Breaks on short strips (certain):** Fountain writes outside its arrays when the strip has 18 LEDs or fewer. This corrupts memory. Salut shows nothing on 15 LEDs or fewer and allocates heap every frame.
- **Corrections to what was "known":**
  - `secureRandom` is cheap. It reads a hardware register and does one modulo.
  - The watchdog workaround is not needed. 18 ms is far below the 3.2 s soft-watchdog limit.
  - The real risk is that interrupts stay off for the whole 18 ms send (likely, library source not on this machine).
- **Memory:** about 13 B per LED, plus about 11.5 KB of palette caches. The caches are allocated up front even though they are lazy.
- **Recommendation:** port the algorithms almost verbatim, but run each step from a fixed wall-clock timestep. Move palettes and the brightness curve into PROGMEM. Use `uint16_t` indices. Drive GPIO2 with NeoPixelBus UART1 (GPIO2 is the UART1 TX pin).

Certainty words: **certain** = read in source or derived by arithmetic from source. **likely** = an inference or estimate that was not measured on hardware.

Line references to `garland.cpp` are real file lines. Paths are relative to `/home/dmitry/dev/my/proj/espurna/code/espurna/` unless stated.

---

## 1. Architecture as-is

### 1.1 Module wiring
- Globals: 14 palettes `pals` (garland.cpp:106-148) and `one_color_palette` (garland.cpp:150), a `unique_ptr` that is replaced on each colour command.
- `Adafruit_NeoPixel pixels(GarlandLeds, GarlandPin, NEO_GRB+NEO_KHZ800)` (garland.cpp:152-156).
- `Scene<GarlandLeds> scene` (garland.cpp:157) holds the buffers.
- `std::array<Anim*,18> anims` is filled with `new` at static init (garland.cpp:159-178).
- **The LED count is compile-time (certain):** `template <uint16_t Leds> class Scene` (scene.h:31), `GARLAND_LEDS` default 60 (config/general.h:239-241).
  - The uncommitted `env:garland-esp01s` (code/platformio.ini:1080-1082) sets `GARLAND_DATA_PIN=2` but not `GARLAND_LEDS`. It therefore builds for 60 LEDs.
  - The env does not set `board_build.f_cpu`, so it runs at 80 MHz (likely; only a TLS env sets 160 MHz, platformio.ini:319).
- Setup (garland.cpp:725-748):
  - `setAnim(anims[0])`, then `setPalette(&pals[0])`, which already calls `Anim::Setup`.
  - Only then `setPals(...)` (garland.cpp:744). The first `Setup` therefore receives `pals=nullptr, palsNum=0`.
  - This is a latent bug (certain): if the start animation were CrossWaves, `&pals[secureRandom(0)]` would dereference null (anim_waves.h:98).
  - The start animation runs for `_currentDuration = 12000` ms (garland.cpp:747).

### 1.2 Scene state machine (scene.h:93-97, garland.cpp:498-576)
`Scene::run()` is called once per ESPurna loop (garland.cpp:382). State is one of `Calculate → Transition → Show`, gated by `cyclesRemain`:

| Step | Condition | Action |
|---|---|---|
| Calculate | `state==Calculate \|\| cyclesRemain<1` (garland.cpp:501) | `cycleSum = sceneCycleFactor * anim->getCycleFactor() + cycleTail`; `cyclesRemain=(int)cycleSum`; if <1, clamp to 1 and zero the tail, else keep the fractional tail (garland.cpp:503-511). Run `anim->Run()` (garland.cpp:514). |
| Transition | `cyclesRemain<3` (garland.cpp:523) | Compute pixels: cross-fade, curve, brightness → `setPixelColor` (garland.cpp:523-553) |
| Show | `cyclesRemain<2` (garland.cpp:555) | `pixels.show()` (garland.cpp:566) |
| always | | `--cyclesRemain` (garland.cpp:575) |

- Traced by hand (certain): with `cyclesRemain=N`, one animation step takes exactly N loop calls.
  - N=1: all three stages run in one call.
  - N=2: Calculate and pixels in call 1, show in call 2.
  - N≥3: Calculate in call 1, pixels in call N-1, show in call N. The calls in between do nothing.
- `cycleTail` spreads a fractional N over steps: 2.5 gives 2, 3, 2, 3… (comment scene.h:79-83).
- Exactly one frame is sent per animation step. The idle loops produce no output.

### 1.3 Speed mapping
- `cycleFactor = (70 - speed) / 10` (garland.cpp:487, scene.h:44, constants scene.h:27-29).
- Speed 60 → 1.0, 50 → 2.0, 40 → 3.0, 30 → 4.0, 10 → 6.0.
- Speed 61..70 → <1, clamped to 1 step per loop (no faster). Speed >70 → negative, also clamped (certain, garland.cpp:505-508).
- Per-animation multipliers (`Anim::cycleFactor`, anim.h:54): Assemble 2 (anim_assemble.h:20), Spread 2 (anim_spread.h:31), Dolphins 3 (anim_dolphins.h:13), Fountain 4 (anim_fountain.h:13). All others 1.
- The defaults disagree (certain):
  - First boot reads `getSetting("garlandSpeed", 50)` (garland.cpp:190), giving factor 2.
  - "Set default" uses `GARLAND_SCENE_DEFAULT_SPEED 40` (scene.h:29, garland.cpp:494), giving factor 3.
  - The header comment says the range is 30-60 (garland.cpp:31). The web slider is 10-70 (html/src/panel-garland.html:23).
  - `speed` is read as `float`, then passed as `byte` (garland.cpp:190-191).

### 1.4 Timing depends on loop rate (certain mechanism, likely figures)
- The ESPurna loop ends with `espurna::time::delay(loop_delay)` (main.cpp:155). The default is 10 ms (config/general.h:24), clamped to 10..300 ms by the `loopDelay` setting (main.cpp:44-61).
- So one animation step takes `N × (10 ms + other modules' loop work) + calc + pixel + show`.
- WS2812 at 800 kHz costs 30 µs per LED: 600 LEDs = 18 ms, 60 LEDs = 1.8 ms. The header's "1870 mcs" (garland.cpp:9) matches 60 LEDs, not the 300 the comment claims.

| Strip | Speed setting | N | Step period (est.) | Steps/s |
|---|---|---|---|---|
| 60 LEDs | 50 (boot default) | 2 | 2×10 + 1.8 + ~1 ≈ 23 ms | ~43 |
| 60 LEDs | 40 ("Set default") | 3 | ≈ 33 ms | ~30 |
| 600 LEDs | 50 | 2 | 2×10 + 18 + ~3 ≈ 41 ms | ~24 |
| 600 LEDs | 50, Fountain (×4) | 8 | ≈ 101 ms | ~10 |

- **Conclusion (certain):** animation speed is tied to loop frequency. It changes with LED count, with the `loopDelay` setting, and with WiFi/MQTT/web load. All per-step constants (comet speed in LEDs/step, fade per step, phases) inherit this.
- Only two things use wall-clock time:
  - the 1 s cross-fade (`transms`, garland.cpp:580, 527);
  - scene durations (garland.cpp:384-385).
- Consequence (likely, estimated): at 600 LEDs, Assemble at speed 50 runs at N=4, about 61 ms per step. Lighting 600 LEDs one per step takes about 36 s. The random scene length is 15-30 s (garland.cpp:92-93, 408), so the glow and fade phases are never seen.
  - `Anim::finishedycle()` always returns `true` (anim.h:23). No animation overrides it (grep: only scene.h:37 calls it). The "wait for cycle end" check at garland.cpp:385 is therefore dead code.
  - The start animation has the same problem: it sweeps 600 LEDs at about 40 ms per step, about 24 s, but its scene lasts 12 s.

### 1.5 Double buffers and cross-fade (scene.h:59-68, garland.cpp:523-553, 579-592)
- There are two buffers, `_leds1` and `_leds2`. `setupImpl()` swaps `_leds` to the other one and calls `anim->Setup` (garland.cpp:583-590). The old buffer keeps the last frame of the previous animation.
- During the transition, `transc = (transms - millis()) / 1000.0f` runs from 1 to 0. For each LED, `c = _leds[i].interpolate(leds_prev[i], transc)`: 3 float multiplies per LED, plus float→int conversions (color.h:43-48, garland.cpp:533).
- The new buffer is **not cleared** on swap (certain, garland.cpp:579-592). Animations that read `leds[]` before writing it inherit the frame from two scenes ago:
  - Fly scrolls it out (anim_fly.h:23-33).
  - Start fades it (anim_start.h:20-22).
  - Sparkr dims it (see §2.4).
- `setUpOnPalChange = true` (scene.h:103): `setPalette` itself performs the setup (garland.cpp:469-474), and `Scene::setup()` only resets statistics (garland.cpp:595-607).

### 1.6 Brightness curve `bri_lvl` and master brightness
- The table has 256 entries (scene.h:112-121) and lives in RAM inside `Scene` (not PROGMEM).
- The curve is steeper than gamma 2.5 in the mid-range. Fitted exponent: 2.1 at input 32, 2.5 at 64, 3.06 at 128, 3.55 at 192. It behaves like an exponential dimming curve. Reproduce it verbatim.
- Output per channel = `bri_lvl[c] * brightness / 256` (garland.cpp:534-536, 542-544). At brightness 255 the maximum output is 254, not 255 (certain, minor).
- The library's own brightness is not used. Packing to `uint32` and back through `setPixelColor` costs one extra call per LED.

### 1.7 Palette model and cache (garland/palette.h)
- `Palette{name, bright, vector<Color> colors, vector<Color> cache(256)}` (palette.h:14, 109-114).
  - The `bright` flag is used only by Waves to choose fade depth (anim_waves.h:83, 101).
- `getPalColor(float i)`: cyclic linear interpolation between neighbouring colours, using `trunc` and float math (palette.h:25-32). The palette wraps from the last colour back to the first. The Heat comment warns about this (garland.cpp:119-121).
- `getCachedPalColor(byte i)`: lazy 256-entry cache. A black result is stored as `Color(1)` = (0,0,1), because "empty" doubles as "not cached" (palette.h:34-44, certain).
- `getRndInterpColor` interpolates between two random colours (palette.h:60-66). `getRndNeighborInterpColor` does the same for adjacent colours (palette.h:49-55); it is unused.
- `getContrastColor(prev)`: up to 10 tries for a colour with L1 distance >220 (palette.h:68-83).
  - Bug (certain): with a **one-colour palette** every try has distance 0. `bestColor` stays default `Color()`, which is **black**.
  - Effect: Glow, Sparkr and PixieDust alternate between the chosen colour and black.
- `getCloseCleanColor` returns the *farthest* colour, despite its name (palette.h:89-102). It is unused (grep).
- `max_bright` (double math) and `isCloseTo` (color.h:74-92) are unused.
- Cache cost (certain): `_cache(256)` is allocated in the constructor. That is 768 B of heap per palette, 15 palettes ≈ 11.5 KB, even for palettes never used. A new 768 B is allocated on every MQTT colour command (garland.cpp:333, 350).

### 1.8 One-colour palette: freed palette still in use (certain)
- `one_color_palette.reset(new Palette(...))` (garland.cpp:333, 350) frees the old palette.
- In both colour branches `scene_setup_required` is **not** set. Only the named-palette branch sets it (garland.cpp:343).
- So a command with only `{"palette":255}` or `{"palette":"0x0000FF"}` frees the old palette and never calls `setupScene`. If the current palette was the one-colour palette, then `Scene::_palette`, `Anim::palette` and `ColorWave::Params::palette` all still point at freed memory. This is use-after-free on the next `Run()`.
- Even when the current palette is a named one, the colour-only command is silently a no-op: the documented example does nothing on its own (garland.cpp:35-38).

### 1.9 Command defaults (certain)
- `newAnim = anims[0]` (Start) and `newPalette = &pals[0]` (RGB) are the defaults (garland.cpp:317, 330).
- A command naming only a palette therefore switches to the Start animation. A command naming only an animation switches to the RGB palette.
- All 4 Waves variants share the name `"Waves"` (anim_waves.h:17), and the name lookup takes the first match (garland.cpp:318-327). Only LongWaves can be selected by MQTT. The four variants are also indistinguishable in the logs.
- The header lists a palette "Stripe" (garland.cpp:34) that does not exist. The animation list there (garland.cpp:32) omits Glow, Fountain, RandRun, Waves and Start.
- The MQTT payload is parsed from `payload.begin()` of a `StringView` (garland.cpp:425). This assumes null termination (likely safe in ESPurna, not verified).

### 1.10 Anim base helpers (anim.h, garland.cpp:618-693)
- `Setup` copies pointers and calls `SetupImpl` (garland.cpp:620-630). Shared scratch buffers are `ledstmp` (Color[Leds]) and `seq` (byte[Leds]).
- `initSeq`: `seq[i]=i` into a `byte`. It truncates for i≥256 (garland.cpp:632-635, certain).
- `shuffleSeq`: for each i, swap with `ind = rngb()*numLeds/256` stored in a **byte** (garland.cpp:639).
  - It truncates for numLeds>256.
  - It is also not Fisher-Yates (the swap target ranges over the whole array), so permutations are biased (certain).
- Glow (spatial brightness ripple):
  - `glowSetUp`: `braPhaseSpd` ∈ {4..8, -8..-5}, stored in a byte, so it works modulo 256. `braFreq` ∈ 20..59 (garland.cpp:646-652).
  - `glowForEachLed(i)`: `int8 bra = braPhase + i*braFreq; bra = 127 + (abs(bra)>>1); leds[i] = leds[i].brightness(bra)` (garland.cpp:654-658).
  - Result: brightness 127..191 of 255, i.e. 50-75 %.
  - It only works through two implementation-defined conversions. 127+64 is stored in `int8` (c_types.h:43 `signed char`), wraps negative, and is converted back to `byte` by `brightness(byte)`. The rewrite should compute this in `uint8_t`.
  - `brightness(k)` does 3 integer divisions by 255 per LED (color.h:51-56).
- `flashRandomLeds(dp)`: `numLeds*dp/1000` random LEDs set to white (garland.cpp:664-670). On numLeds=0 it calls `secureRandom(0)` = 0, then writes `leds[0]`, out of bounds.
- `rng()`: xorshift plus `micros()` added on every call (garland.cpp:672-679). `rngb` is its low byte.
- `fiftyFifty`/`randDir` use `secureRandom(2)`.
- **`secureRandom` cost (certain):** `RANDOM_REG32 % howbig`, with `howbig==0` returning 0 and `howsmall>=howbig` returning `howsmall` (framework WMath.cpp:57-69). That is one register read plus one software division, about 1 µs. It is **not** slow, and calling `rng()` (a `micros()` call plus xorshift) costs about the same. These guard rules hide most small-strip bugs: they return a clamped value instead of crashing.

### 1.11 Output driver and watchdog
- `ESP.wdtDisable()` and `wdtEnable(5000)` run around `show()` when compiled with `Leds>100` (garland.cpp:563-569).
- `wdtDisable` only stops the *software* watchdog, which trips after about 3.2 s. `wdtEnable`'s timeout argument is ignored (framework Esp.cpp:95-100, 107-112).
- Sending 600 LEDs takes 18 ms, so this workaround is **unnecessary** (certain).
- The real cost (likely; Adafruit source is not on this machine): Adafruit NeoPixel bit-bangs with `noInterrupts()` for the whole frame on ESP8266. That is 18 ms with interrupts off at 600 LEDs, which risks WiFi timing.

---

## 2. Per animation

Legend:
- **T** = uses `ledstmp`, **S** = uses `seq`, **<256** = breaks above 256 LEDs.
- **Small strip** = behaviour at 1-5 LEDs (and the stated threshold).
- Memory is beyond the shared buffers.

### 2.1 Start — anim_start.h (index 0, the boot animation)
- **Algorithm:** phase 0..numLeds-1 sets `leds[phase]` to white and fades every LED by 50 per step: a white comet sweeps the strip.
- From numLeds on, every channel = `clamp(numLeds+255-phase+rngb(), 0, 255)`. This is white noise that dims to black over about 255 steps. `phase` advances by 2 per step in that branch (anim_start.h:35, 38).
- **State:** `phase`. **Memory:** none. **T/S:** no. **<256:** no.
- **Palette:** none (always white).
- **Small strip:** fine.
- **Defects:**
  - It never ends by itself.
  - At 600 LEDs the sweep takes about 24 s, longer than its 12 s slot (see §1.4, likely).
  - It reads the uncleared buffer (fade).
- **Float:** none. **secureRandom:** none (uses `rngb` per channel per LED, 3×numLeds calls per step, anim_start.h:25-33).

### 2.2 Glow — anim_glow.h
- **Algorithm:** one colour fills the whole strip and cross-fades from `prevColor` to `curColor`.
  - `colorInterp += 0.010..0.019` per step, so one transition takes 53-100 steps (anim_glow.h:22, 29).
  - The next colour comes from `getContrastColor`.
  - The glow ripple is applied per LED.
  - Optional white flashes: `flashDeciPercent` ∈ {0, 5..19} per mille (anim_glow.h:23).
- **State:** 2 floats, 1 `uint16`, 2 colours. **T/S:** no. **<256:** no.
- **Palette:** random interpolated colours plus contrast picks.
- **Defects:**
  - `inc` reverses the loop order, but each LED gets the same value either way: a no-op (anim_glow.h:36-39, certain).
  - Flashes need `numLeds*dp/1000 ≥ 1`, so they never appear below 53 LEDs (dp=19), and below 200 LEDs at dp=5 (certain).
  - The one-colour palette alternates with black (§1.7).
- **Float:** one interpolation per step (not per LED). **secureRandom:** one per flash.

### 2.3 PixieDust — anim_pixiedust.h
- **Algorithm:** a boundary `phase` sweeps the strip. LEDs on one side show `curColor` and the other side `prevColor`, with the glow ripple.
  - A 20-LED zone (`DUST_LENGTH`, anim_pixiedust.h:7) around the boundary mixes white with noise: `mix = |k-phase|*255/20 + rngb()-125`, then `sparkleColor.interpolate(leds[k], mix/255.f)` (anim_pixiedust.h:54-63).
  - The forward direction runs `phase` from -10 to 4·numLeds. The reverse direction runs from numLeds+10 down to -3·numLeds. So after each crossing the strip holds still for about 3·numLeds steps.
- **State:** `phase`, `inc`, 2 colours. **T/S:** no. **<256:** no.
- **Palette:** forward uses `getRndInterpColor` (anim_pixiedust.h:38), reverse uses `getContrastColor` (anim_pixiedust.h:49). The two directions disagree (certain).
- **Small strip:** fine.
- **Float:** up to 20 float interpolations per step (3 multiplies each, plus a divide).

### 2.4 Sparkr — anim_sparkr.h
- **Algorithm:** a random permutation `seq`. Step `phase`: the LEDs `seq[0..phase-1]` take `curColor`, `seq[phase]` takes white, the rest `prevColor`. This is a random-order colour fill.
  - After the fill there is an idle phase (numLeds < phase ≤ 2·numLeds) with a 1/3 chance per step of a white spark (`SPARK_PROB 3`, anim_sparkr.h:7, 33-38).
  - Then the next contrast colour is chosen and the permutation is reshuffled.
- **State:** `phase`, 2 colours. **S:** yes (permutation). **<256: yes.**
- **Defects:**
  - `byte pos = seq[i]` (anim_sparkr.h:25), plus the `initSeq`/`shuffleSeq` byte truncation (garland.cpp:632-644). For >256 LEDs only indices 0..255 are ever written (certain).
  - LEDs 256+ keep stale buffer content and are dimmed by glow every step, so they go dark.
  - Glow is applied to `leds[i]`, not `leds[pos]` (anim_sparkr.h:29, certain). Whether an LED ends up dimmed depends on whether its permutation slot comes before or after i. Result: a random half of the LEDs glow, and the sparkle can be dimmed. Likely unintended.
  - The one-colour palette alternates with black.
- **Small strip:** fine. **Float:** none. **secureRandom:** one per idle step.

### 2.5 Stars — anim_stars.h
- **Algorithm:** each LED has a phase in `seq`. Values <254 are a star that ramps up through 0..127 and down through 128..253, step +2, so a star lives 127 steps. 255 means off.
  - Each step, with chance 1/`inc` (`inc` 2..4), a random LED that is off gets phase 0 and a new colour in `ledstmp` (anim_stars.h:43-49).
- **State:** `inc`. **T:** colour per star. **S:** phase per LED. **<256: yes.**
- **Defects:**
  - `byte pos = secureRandom(numLeds)` (anim_stars.h:44): above 256 LEDs stars appear only at 0..255. At 600 LEDs, positions 0..87 get double probability (certain).
  - Star density does not depend on length: at most about 127/`inc` = 32-63 stars at once. Sparse on 600 LEDs, saturated on 5.
- **Small strip:** fine. **Float:** none. `brightness()` = 3 divisions per lit LED.

### 2.6 Spread — anim_spread.h
- **Algorithm:** random "drops" whose colour (in `ledstmp[i]`) paints ±`width` LEDs around i, 50 % blended with what is already there.
  - Each drop's source colour fades by `fade_ind` (1..19) per step.
  - A new drop spawns with chance 1/`inc` (`inc` 2..3) at a position with no active drop within ±15 (5 tries, anim_spread.h:14-27).
- **State:** `fade_ind`, `inc`. **T:** drop colour. **S:** width counter per LED. **<256:** no.
- **Defects:**
  - `SetupImpl` does not clear `ledstmp` (anim_spread.h:34-40, certain). Leftover colours from Stars, RandRun, Assemble or Waves all become drops in the first step.
  - The width counter `seq[i]--` underflows a byte (anim_spread.h:60). `width = maxWidth - seq[i]` is stored in a byte (anim_spread.h:57). So the width grows 1, 2, …, 15, then 16, 17, … up to about 255 until the colour fades out (certain).
  - `maxWidth=15` is therefore not a maximum. Paint work per drop can reach 511 LEDs × a float blend, and with `fade_ind=1` a drop lives up to 255 steps. This is a hot spot (§4).
- **Small strip:** fine (bounds-checked).
- **Float:** `interpolate(c, 0.5)` per painted pixel (anim_spread.h:55). Replace with `(a+b)>>1`.

### 2.7 RandCyc — anim_randcyc.h
- **Algorithm:** each LED holds a palette index in `seq` (random at setup). Each step `leds[i] = cachedPal(seq[i]); seq[i] += rngb()>>6` (0..3, anim_randcyc.h:18-21). Each LED walks the palette at a random rate.
- **State:** none. **S:** palette index (byte by design, correct). **<256:** no.
- **Small strip:** fine. **Float:** only on cache misses.
- **Cost:** `rngb()` per LED per step, so 600 `micros()` calls.

### 2.8 Fly — anim_fly.h
- **Algorithm:** the strip shifts by one LED per step toward one end.
  - At the launch end, with chance 1/|inc| (5..14), a new random colour starts with `phase=pos` (tail length 2..14).
  - Each step writes `curColor*phase/pos` and decrements `phase`. Each "fly" is a pulse that fades to black (anim_fly.h:13-41).
- **State:** `pos`, `inc`, `phase`, `curColor`. **T/S:** no. **<256: yes.**
- **Defects:**
  - `byte launchpos = numLeds-1` (anim_fly.h:22, 24): at 600 LEDs it becomes 87.
  - When `inc>0`, flies launch mid-strip. `leds[599]` is never written, so its stale value shifts down into 88..599 and the whole section freezes to one colour (certain).
  - It inherits the uncleared buffer.
- **Small strip:** 1 LED is fine (the loops run empty).
- **numLeds=0:** `launchpos=255`, out of bounds (relevant once the count is a runtime setting).
- **Float:** none. **Division:** `/pos` with pos ≥ 2.

### 2.9 Comets — anim_comets.h
- **Algorithm:** 5 comets in a `std::list`.
  - Each comet has a direction, length 10..29, a float speed 0.4..1.9 LEDs/step and a float head.
  - Each comet holds a precomputed linear-fade gradient in `unique_ptr<Color[]>` (anim_comets.h:48-65).
  - Each step: clear the strip, draw every comet, advance it, and respawn it when its head and tail are both off one end (anim_comets.h:27-44).
- **State:** the list of 5. **Memory:** up to 5 × (29×3 B + ~40 B node/object) ≈ 0.6 KB heap. **T/S:** no. **<256:** no.
- **Defects:** a respawn is `c = {palette, numLeds}`, which does `new Color[len]` inside `Run` (anim_comets.h:34, 58). That is heap churn and fragmentation (certain mechanism; fragmentation likely).
- **Small strip:** fine (1 LED: `secureRandom(0,0)=0`). Comets respawn often.
- **Float:** one float add per comet per step, and float→int per drawn pixel (anim_comets.h:38).

### 2.10 Assemble — anim_assemble.h
- **Algorithm:** `ledstmp` holds a palette gradient, stepping the cache index by ±1..8 per LED (anim_assemble.h:23-37). It runs three phases:
  1. Assemble: light one LED per step in shuffled order.
  2. Glow: numLeds/2 steps of the ripple over the full gradient.
  3. Fade: turn one LED per step off in the same order. Then repeat.
- **State:** `Phases phase` (shadows `Anim::phase`), `pos`, `inc`. **T:** target gradient. **S:** permutation. **<256: yes.**
- **Defects:**
  - `byte cur_point = seq[pos]` (anim_assemble.h:47, 68) plus the byte truncation in `initSeq`/`shuffleSeq`. Above 256 LEDs only LEDs 0..255 ever light (certain).
  - `SetupImpl` resets `pos` but **not** `phase` (anim_assemble.h:22-42, certain). A rerun resumes in the Glow or Fade phase of the previous run.
  - The cycle is too long for 600 LEDs (§1.4).
- **Small strip:** 1 LED gives `numLeds/2 = 0`, so the Glow phase is skipped. Otherwise fine.
- **Float:** none per step.

### 2.11 Dolphins — anim_dolphins.h
- **Algorithm:** 5 "dolphins".
  - Each has a triangular brightness bump (length 10..29, peak at the middle, anim_dolphins.h:66-75).
  - It emerges at `start`, travels its own length at 1..2 LEDs/step, then vanishes (anim_dolphins.h:78-112).
  - `seq` serves as a per-step occupancy map. A finished dolphin is replaced only if a new random one fits (up to 4 tries, anim_dolphins.h:39-49).
- **State:** a vector of 5. **Memory:** 5 × (~32 B + len×3). **S:** occupancy (0/1, so no 256 limit). **<256:** no.
- **Defects:**
  - The bounds check `j > 0` skips LED 0. LED 0 is never lit (anim_dolphins.h:87, 105, 118, certain).
  - Each step, every finished dolphin builds up to 4 temporary `Dolphin`s, each with `new Color[len]` plus `getRndInterpColor`. Worst case is 20 allocations per step on a crowded strip (anim_dolphins.h:42, 68).
- **Small strip:** when numLeds < len, `secureRandom(0, numLeds-len)` returns 0 or `start=len`, outside the strip. Bounds checks keep it safe. Partial or empty display, no crash.
- **Float:** none. Integer divisions only at construction.

### 2.12 Salut — anim_salut.h
- **Algorithm:** one firework "shot".
  - It has 30..39 sparks starting at a random centre in [15, numLeds-15).
  - Each spark has speed 0.1..2.4, deceleration 0.1..0.2 per step and a direction. It moves until its speed reaches 0, then fades by 5 per step.
  - When a spark goes dark, there is a 10 % chance of a white flash (`secureRandom(10)>8`, anim_salut.h:59).
  - When all sparks are done, a new shot is made (anim_salut.h:27-35).
- **State:** a vector of 1 `Shot`. **Memory:** a `Spark` is about 24 B, so a shot is about 0.95 KB heap, reallocated per shot (anim_salut.h:76). **T/S:** no. **<256:** no.
- **Defects:**
  - At numLeds ≤ 30, `secureRandom(15, numLeds-15)` returns 15 (anim_salut.h:75), so the centre is fixed at 15.
  - At numLeds ≤ 15 every spark starts off the strip, so nothing is ever shown and a new 1 KB shot is allocated **every step** (certain).
  - `Spark() = default` runs the default member initialisers (5 `secureRandom` calls) for each array element, and they are then overwritten. The work is doubled (anim_salut.h:41-49, 76-79).
- **Float:** about 3 float operations per spark per step (≤39 sparks). Acceptable.

### 2.13 Fountain — anim_fountain.h
- **Algorithm:** 3 fountains, each with length 5..9 and a random colour per point.
  - Each starts in [len, numLeds-len), with a 40 % chance of being mirrored to `dir=-1`.
  - Each draws a pattern symmetric around `start` that grows outward (dir 1) or inward (dir -1) at 1..2 per step.
  - `seq` is the occupancy map and respawn works as in Dolphins (anim_fountain.h:22-44, 70-105).
- **State:** a vector of 3. **Memory:** 3 × (~24 B + len×3). **S:** occupancy. **<256:** no.
- **Defects:**
  - **Out-of-bounds writes (certain):** `leds[start±p]`, `leds[start±len∓p]` and `seq[start±i]` have **no bounds check** (anim_fountain.h:79-83, 99-100, 110). This is safe only while `numLeds > 2·len`.
  - At numLeds ≤ 2·len (any strip ≤ 18 LEDs; always at ≤ 10), `secureRandom(len, numLeds-len)` returns `len`. Writes then reach index 2·len-1. With `dir=-1`, `start = numLeds-len-1` can go negative and writes go below index 0.
  - The writes land in the neighbouring `Scene` arrays, which is memory corruption.
  - `HaveEnoughSpace` uses `&&` (anim_fountain.h:110), so it rejects only when *both* sides are occupied. Overlaps are allowed. Likely meant to be `||`.
  - Respawn does heap churn like Dolphins (anim_fountain.h:36, 63).
  - `SetupImpl` does `clear()` and re-emplaces.
- **Float:** none.

### 2.14 RandRun — anim_randrun.h
- **Algorithm:** `ledstmp` holds random colours. Each step rotates the strip by a float `pos += (0.20..0.89)*dir`. `leds[i] = ledstmp[(i+pos) mod n]` plus glow (anim_randrun.h:29-41).
- **State:** float `speed`, float `pos`, `dir`. **T:** pattern. **<256:** no.
- **Small strip:** fine. The float wrap stays in range (j < 2n before one subtraction).
- **Defects:** none functional. It uses `DEBUG_MSG_P` inside `SetupImpl`.
- **Float:** `int j = i + pos` is a soft-float add plus a float→int per LED per step (anim_randrun.h:35). At 600 LEDs that is 1200 soft-float operations per step. Use Q8.8 or Q16.16.

### 2.15-2.18 Waves (4 types) — anim_waves.h + color_wave.h
Common `ColorWave` (color_wave.h):
- A float `head` starts at 0 (`startEmpty`) or at numLeds-1. LEDs with index > head are black (color_wave.h:51-53).
- Otherwise `dist = head - i`:
  - Colour = clean palette colour `dist/waveLen` (bands), or cached palette index `dist*5120/waveLen/numLeds` truncated to a byte (color_wave.h:60-61).
  - Optional brightness fade per band: triangular for `Wave`, sawtooth for `Comet` (color_wave.h:63-73).
- `pixelCache` (`ledstmp`) memoises colours and is shifted by the integer head advance in `move()` (color_wave.h:82-96).

Common defects:
- **`head` grows without bound (certain):** it never wraps.
  - `uint16_t dist = head - i` breaks once head > 65535+i.
  - `uint16_t prevHead = head` converts a float >65535 to `uint16`, which is undefined behaviour (color_wave.h:59, 83-85, 100).
  - At speed 2 and about 40 steps/s that takes about 14 min. It is reachable only with an infinite-duration MQTT command (`LONG_MAX`, garland.cpp:357).
- The constructor's parameter `params` shadows the member. The `speed<0` fix-up edits the parameter copy, not the member, so it has no effect (color_wave.h:24-28, certain, harmless today).
- The palette index depends on `numLeds`: the palette repeats every `waveLen·numLeds/20` LEDs. Changing the LED count changes the look (certain; note it for a faithful port).
- Per uncached LED: 2-3 runtime integer divisions plus a modulo, and float compare/subtract (color_wave.h:51, 59-61).
- `numLeds=0` would divide by zero at color_wave.h:61.

Per type:
- **2.15 LongWaves:**
  - Parameters: waveLen 50..99, 20 % clean colours, no fade, speed 0.5..1.4, cache=`ledstmp`, plus glow (anim_waves.h:72-78, 53-61).
  - **T:** cache. **<256:** no.
  - It is the only Waves type selectable by name (§1.9).
- **2.16 ShortWaves:** waveLen 10..29, fade 180..219 if the palette is bright, else 0, cache=`ledstmp` (anim_waves.h:80-87).
- **2.17 Comets (wave):** waveLen 10..39, sawtooth fade 255/waveLen, 40 % clean colours (anim_waves.h:89-95). This is a different effect from `AnimComets`.
- **2.18 CrossWaves:**
  - Two waves in opposite directions, each with a **random palette from `pals`**. The scene palette is ignored except for its `bright` flag.
  - Each is a Wave or Comet type (anim_waves.h:31-44, 97-105).
  - wave1 is cached in `ledstmp`; wave2 is uncached.
  - Blend: `interpolate(…, 0.5)` per LED, which is a float hot loop (anim_waves.h:63-65).
  - `&pals[secureRandom(palsNum)]` dereferences null if `palsNum==0` (the setup ordering in §1.1).

Memory: an `AnimWaves` holds 2 `ColorWave`s (~40 B each). All 4 instances are allocated permanently.

### 2.19 Small-strip and >256 matrix

| Animation | >256 LEDs | 1-5 LEDs |
|---|---|---|
| Start, Glow, PixieDust, RandCyc, RandRun, Comets, Spread, LongWaves, ShortWaves, Wave-Comets, CrossWaves | ok | ok |
| Sparkr | **broken** (byte seq/pos) | ok |
| Stars | **broken** (byte pos) | ok |
| Fly | **broken** (byte launchpos) | ok |
| Assemble | **broken** (byte seq) | ok (glow phase skipped at 1) |
| Dolphins | ok (LED 0 never lit) | degraded, safe |
| Salut | ok | **empty forever + heap churn** (≤15) |
| Fountain | ok | **memory corruption** (≤18) |

---

## 3. Palettes (exact, reproduce verbatim)

Source: garland.cpp:106-150. Order matters: index 0 (RGB) is the default palette of a command.

| # | Name | bright | Colours (0xRRGGBB, in order) |
|---|---|---|---|
| 0 | RGB | true | 0xFF0000, 0x00FF00, 0x0000FF |
| 1 | Rainbow | true | 0xFF0000, 0xFF8000, 0xFFFF00, 0x00FF00, 0x00FFFF, 0x0000FF, 0x5500AB |
| 2 | Party | false | 0x5500AB, 0x84007C, 0xB5004B, 0xE5001B, 0xE81700, 0xB84700, 0xAB7700, 0xABAB00, 0xAB5500, 0xDD2200, 0xF2000E, 0xC2003E, 0x8F0071, 0x5F00A1, 0x2F00D0, 0x0007F9 |
| 3 | Heat | false | 0x700070, 0xFF0000, 0xFFFF00, 0xFFFFCC |
| 4 | Fire | false | 0x300000, 0x440000, 0x880000, 0xFF0000, 0xFF6600, 0xFFCC00 |
| 5 | Blue | true | 0xFFFFFF, 0x0000FF, 0x00FFFF |
| 6 | Sun | true | 0xFFF95B, 0xFFE048, 0xFFC635, 0xFFAD22, 0xFF930F |
| 7 | Lime | true | 0x51F000, 0x6FFF00, 0x96FF00, 0xC9FF00, 0xF0FF00 |
| 8 | Greens | false | 0xE5F2E5, 0x91F086, 0x48BF53, 0x11823B, 0x008000, 0x004D25, 0x18392B, 0x02231C |
| 9 | Pastel | true | 0x75AA68, 0x5960AE, 0xE4BE6C, 0xCA5959, 0x8366AC |
| 10 | Summer | true | 0xB81616, 0xF13057, 0xF68118, 0xF2AB1E, 0xF9CA00, 0xAEF133, 0x19EE9F, 0x0EA7B5, 0x0C457D |
| 11 | Autumn | false | 0x8B1509, 0xCE7612, 0x11805D, 0x801138, 0x32154B, 0x724C04 |
| 12 | Winter | true | 0xCA9EB8, 0xFEEACF, 0xE0ECF2, 0x89E1C9, 0x72C3C5, 0x92C1FF, 0x3E6589, 0x052542 |
| 13 | Gaang | true | 0xE7A532, 0x46A8CA, 0xAF7440, 0xB4D29D, 0x9F5B72, 0x585C82 |
| — | White (one-colour, boot) | true | 0xFFFFFF (garland.cpp:150) |
| — | Color (MQTT one-colour) | true | user value (garland.cpp:333, 350) |

Total: 91 colours in the 14 named palettes. Interpolation is linear per channel and cyclic, so the last colour blends back to the first (palette.h:25-32).

The brightness curve `bri_lvl` (256 B, scene.h:112-121) must also be copied verbatim.

---

## 4. Performance hot spots (ESP8266 LX106, no FPU, no hardware integer divide)

Ordered by cost at 600 LEDs. Times are estimates (likely) unless stated.

1. **Sending the frame:** 18 ms with interrupts off (likely) and the CPU blocked (certain arithmetic, garland.cpp:566). This is the largest single cost and also caps the frame rate.
   - Fix: NeoPixelBus with UART1 on GPIO2. GPIO2 is the ESP8266 UART1 TX pin, so the hardware sends the bits and the CPU stays free. The async UART variant frees the CPU entirely (likely; method names `NeoEsp8266Uart1Ws2812xMethod` / `NeoEsp8266AsyncUart1Ws2812xMethod`, check against the library version).
2. **Cross-fade:** 3 soft-float multiplies plus float→int per LED for 1 s after every scene change (garland.cpp:533, color.h:43-48). About 1800 float multiplies per frame (likely 5-10 ms at 80 MHz).
   - Fix: an 8-bit blend `a + (((b-a)*w) >> 8)` with `w` from `millis()`.
3. **Spread:** float `interpolate(0.5)` per painted pixel, with widths that run away to about 255 (§2.6). Fix: `(a+b)>>1` and a real width cap.
4. **CrossWaves:** float blend per LED, plus an uncached wave2 with 2-3 divisions per LED (anim_waves.h:64, color_wave.h:61).
5. **Glow ripple:** 3 `/255` divisions per LED (color.h:52-54), in Glow, PixieDust, Sparkr, RandRun, Assemble and LongWaves.
   - Fix: `scale8(x,k) = (x*(k+1))>>8`. The same applies to `bri_lvl[c]*brightness/256` (already a shift) and to Stars.
6. **RandRun:** float add and conversion per LED (anim_randrun.h:35). Fix: a Q16.16 position, with an integer offset and an optional subpixel blend.
7. **`micros()` per LED** through `rngb()` in RandCyc and Start (anim_randcyc.h:20, anim_start.h:25-33).
   - Fix: a pure xorshift32 or a lightweight PRNG seeded once from `RANDOM_REG32`.
   - `secureRandom` is not the problem (§1.10). It is never called per LED in a hot loop. Its only per-step uses are spawn decisions.
8. **Heap churn in `Run()`:** Comets, Dolphins, Fountain, Salut (§2.9, 2.11-2.13). Fix: fixed-size particle pools inside the effect object, no `new`.
9. **Palette lookups on a cache miss:** float plus `trunc` (palette.h:25-32). Fix: precompute a 256-entry gradient per palette into one shared RAM LUT on palette change (768 B), or compute it in fixed point on the fly.

**Time base (the main redesign).** Today one step = N loop calls (§1.4). Recommendation:
- Run a *fixed-timestep accumulator*: `acc += now - last; while (acc >= stepMs) { effect.step(); acc -= stepMs; }`. Then render and send at most once per frame.
- `stepMs` = the reference step period × the speed factor. The reference is ~23 ms, matching today's 60-LED, speed-50 look.
- This keeps the integer per-step algorithms verbatim and makes them wall-clock exact, independent of LED count and loop load.
- For new effects, pass `dt_ms` and express rates in LEDs/s in Q16.16.
- Cap the steps per frame (for example 4) so a stall does not spiral.

---

## 5. Memory

**Per LED (certain, from types):**

| Buffer | Bytes/LED | Where |
|---|---|---|
| `_leds1`, `_leds2` | 6 | scene.h:60-61 |
| `_ledstmp` | 3 | scene.h:67 |
| `_seq` | 1 | scene.h:68 |
| NeoPixel pixel buffer | 3 | heap, inside Adafruit (likely; not on disk) |
| **Total** | **13** | 600 LEDs → 7.8 KB |

**Fixed costs:**
- `bri_lvl` 256 B in RAM (scene.h:112).
- Palette caches 15 × 768 B ≈ **11.5 KB heap**, allocated eagerly (palette.h:14).
- Palette colour vectors: 91 × 3 B ≈ 273 B plus vector overhead.
- 18 `Anim` objects on the heap (garland.cpp:159-178), about 60-120 B each. AnimWaves is larger.
- String constants are `constexpr char[]` in RAM (garland.cpp:68-91, alignas(4)). They are not `PSTR`, so they likely sit in RAM.

**Heap use inside animations** (grep for `new`, `unique_ptr`, `vector`, `list`):
- Comets: `std::list` of 5, plus `new Color[len]` per respawn (anim_comets.h:58, 68).
- Dolphins: `std::vector` of 5, plus up to 4 × `new Color[len]` per finished dolphin per step (anim_dolphins.h:42, 68, 129).
- Fountain: `std::vector` of 3, plus `new Color[len]` per respawn attempt (anim_fountain.h:36, 63, 119).
- Salut: `std::vector` of 1 shot, plus `new Spark[30..39]` (≈1 KB) per shot. This happens every step on ≤15 LEDs (anim_salut.h:76, 93).
- Command path: `new Palette` (+768 B) per one-colour command (garland.cpp:333, 350). `DynamicJsonBuffer` per command (garland.cpp:293).
- Queue/sequence: `std::queue<String>` and `std::vector<String>` with no size limit (garland.cpp:102-103, 448-451). An MQTT flood can exhaust the heap (likely).

**Total for the garland at 600 LEDs:** about 7.8 + 11.5 + ~3 ≈ **22 KB**.

A rewrite target is about 7 B per LED: 3 B frame, 3 B blend snapshot (only during a fade) and a shared scratch area. Plus 768 B for one active palette LUT. Total about 5-6 KB at 600 LEDs.

---

## 6. Recommendations for the rewrite

### 6.1 Effect interface
```cpp
struct FrameCtx { Pixels& px; uint16_t n; const PaletteLut& pal; Rng& rng; Scratch& tmp; };
class Effect {
public:
  virtual void setup(FrameCtx&) = 0;          // reset ALL state (fixes Assemble phase, Spread ledstmp)
  virtual void step(FrameCtx&) = 0;           // one fixed-timestep step, integer math
  virtual bool finished() const { return false; } // a real cycle end (Assemble, Start)
  virtual uint8_t stepFactor() const { return 1; } // today's per-anim cycleFactor
};
```
- `n` is a runtime `uint16_t`. Every index and permutation is `uint16_t`, which fixes the four >256 bugs.
- Every effect is bounds-safe for `n ≥ 1`. Clamp the setting to `1..MAX_LEDS`.
- Scratch buffers: a `uint16_t` permutation (2 B per LED) plus a `Color` scratch, provided by the scene and cleared on `setup()`.
- Particle effects use fixed arrays inside the object (Comets 5, Dolphins 5, Fountain 3, Salut 40 sparks). No `new` in `step()`.

### 6.2 Data in flash
- Palettes: `struct PaletteDef { const char* name; bool bright; uint8_t count; const uint32_t* colors; }` with `static const uint32_t PROGMEM` arrays. Copy the hex values verbatim from §3.
- One 768 B RAM LUT, built when the palette is chosen. It reproduces `getCachedPalColor` exactly, including the black→(0,0,1) quirk only if a faithful look matters.
- `bri_lvl` goes in a `PROGMEM` `uint8_t[256]`, read with `pgm_read_byte`, or copied to a RAM table at boot for speed.
- The one-colour palette is a value inside the scene (one colour), not a heap object. This removes the freed-palette bug.

### 6.3 Registry (one file + one line per effect)
- `effects/registry.h` holds `constexpr EffectEntry kEffects[] = { {"Start", &make<Start>}, … };`, or a static-registration macro `REGISTER_EFFECT(Comets)` placed in each effect file. On ESP8266 the simplest robust form is an X-macro list `EFFECTS(X) X(Start) X(Glow) …`.
- Give unique names to the four wave variants: `LongWaves`, `ShortWaves`, `WaveComets`, `CrossWaves`.
- Lazily construct only the active effect into a single aligned storage slot (placement-new into a union or byte buffer sized by `max(sizeof(...))`). This saves the 18 permanent heap objects.

### 6.4 Keep verbatim
- The algorithms of all 18 effects (§2), with their random ranges and constants. Examples:
  - DUST_LENGTH 20, SPARK_PROB 3.
  - Comet len 10..29, speed 0.4..1.9.
  - Salut 30..39 sparks, fade 5.
  - Wave length and fade ranges.
- The glow ripple formula (computed in `uint8_t`).
- The palettes and the `bri_lvl` curve.
- The 1000 ms cross-fade.
- The random scene rotation: 15-30 s, never the same animation or palette twice in a row (garland.cpp:397-410).
- The MQTT command model (immediate / queue / sequence / reset).

### 6.5 Redesign
- The time base: fixed-timestep wall clock (§4), replacing the loop-count `cycleFactor`.
- The LED driver: NeoPixelBus UART1 or async on GPIO2. Drop `wdtDisable`.
- Integer and fixed-point math everywhere: no float in `step()` or in the blend.
- `uint16_t` indices, Fisher-Yates shuffle, PRNG seeded once.
- Clear the new buffer (or the scratch) on effect switch. Reset all effect state in `setup()`.
- Fix the listed defects:
  - Fountain bounds checks and `||`.
  - Dolphins `j >= 0`.
  - Salut centre clamp for short strips.
  - Spread width cap and byte underflow.
  - Sparkr glow on `pos`.
  - Glow's dead `inc`.
  - PixieDust contrast/random inconsistency (choose one).
  - Wave `head` wrap (modulo of the pattern period).
  - The contrast-colour fallback for one-colour palettes (return the colour, not black).
- Commands:
  - A colour-only or palette-only command changes only that field and keeps the current animation. Choose "keep current" instead of "reset to index 0".
  - Every recognised field must count as "setup required".
  - Bound the queue and sequence lengths.
- Make `finished()` real, so scene changes can wait for the end of an animation cycle.

---

## Appendix — web UI (as-is)
- Panel `html/src/panel-garland.html:11-26`:
  - Enabled checkbox.
  - Brightness slider 12..254.
  - Speed slider 10..70.
  - "Set default" button.
- `html/src/garland.mjs:19-37` sends WebSocket actions `garland_switch {status}`, `garland_set_brightness {brightness}`, `garland_set_speed {speed}` and `garland_set_default`. The firmware handles them at garland.cpp:237-263.
- Settings keys: `garlandEnabled`, `garlandBrightness`, `garlandSpeed` (garland.cpp:68-70).
- Menu entry `html/src/menu-list.html:19-20`. Panel included at `html/index.html:100-101`.
- **There is no animation or palette selection in the UI.** They can only be chosen over MQTT `$root/garland/set`.
