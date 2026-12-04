# New effects on the harmonic engine

## Summary

- 38 new effects (28 in 0.5.0-new.1, 10 events and suites in 0.5.0-new.3) built only from harmonic-engine presets (`src/fx/effects/harm_new.cpp`, registry `src/fx/effects_harmnew.def`). None of them is a copy of the 16 existing wave effects; those served only as a reference.
- Six groups: still light, long and slow waves, patterns, light that moves, textures, long stories (several parameters drift on unrelated slow sines, so the picture repeats only after hours).
- One engine change: the opt-in layer flag `lStretch` (a threshold that keeps full brightness). Without it a threshold of `thr` caps the peak at 255 − thr, so narrow beams came out dim.
- Every effect has a measured Effect-slider range and speed cap in `src/fx/effects_tune.def`, from sweeps of the slider at 0/25/50/75/100 % and the speed slider at 0, 50 and 100 %.
- 0.5.0-new.3 adds time to the engine. **Events**: a layer that appears only now and then (lightning, a shooting star, a gust, a drop, a firefly), each time in a new place. **Suites**: several looks played in turn with long cross-fades (Evening Story, Weather, Slow Medley). Together these make 10 new effects that change over minutes instead of repeating every few seconds.
- **Still effects cost nothing after the first frame.** A preset with no motion (Still Gradient, Bulb String, and Solid on a one-colour palette = "Steady light") marks itself still. The scene then stops calling it, and the LEDs are not converted or re-sent until brightness, the Effect slider, the palette, glitter or the LED count changes. No separate static engine was needed.
- **Engine speed-up:** a layer whose colour is the same along the strip computes it once instead of per LED, and the hue mode lost a redundant brightness pass. Prism (the heaviest hue effect) dropped from 13.9 to 8.8 µs per frame (−37 %). All 118 earlier effects stay bit-identical (20 s of every effect compared against 0.5.0-new.2).
- **"By engine" grouping on the Effects page**: Harmonic engine (the 16 harmonic copies of classic effects plus all 38 new ones, registry tag `hm`) and Classic.
- Review page with a live strip, a 10-minute time picture, Keep/Drop and a comment per effect: https://claude.ai/artifact/Ya1iSovoku1acSMfmjBhGj

## What the engine can do (the parameters that matter for new looks)

Units: phase 65536 = one cycle. `step` = phase per LED (with `kStrip`: repeats per strip × 256; with `kLen`: a cycle length in LEDs, or strips × 256). `speed` = phase per ms × 16, so 1049 ≈ one cycle per second (with `kLedSpeed`: LEDs per 100 s). A sine parameter `S(lo, hi, bpm)` swings once every 15360 / bpm seconds; `R(lo, hi, slot)` is drawn once per start.

| Knob | What it does to the picture | Useful range found |
|---|---|---|
| Colour wave `c0` step | how many colour cycles fit on the strip | 256–1024 with `kStrip` for calm; 1000–7000 per LED for patterns |
| Second colour wave `c1` | averaged with c0: crossing produces panes, beats and moire | steps 5–20 % apart give slow beats (Moire) |
| Colour wave offset as a sine | the whole picture swings without travelling (Sway, Searchlights) | 15–30 s swing periods |
| Brightness wave `b` | light pattern over the colour: breath, beams, chases | `kSin2`/`kCubic` for soft beams, `kSquare` for chases, `kHeart` for beats |
| `thr` + `lStretch` | cuts the brightness wave into narrow beams that stay at full brightness | thr 40–180 |
| `lCoupled` | brightness = colour index: dark gaps where the palette index is low (Kaleidoscope, Lava, Harp) | with thr 40–120 |
| `kBands` + `edge` | clean palette colours as blocks; `edge` softens borders | edge 0 hard … 255 smooth (Melt swings it) |
| `kHue` + three `kAdd` layers | red, green and blue light waves that mix additively (Prism) | hue offsets 1/3 apart |
| Spot dots (`lSpot`) | 1–8 dots whose position is a wave of time; dot k runs at (div+k)/div speed | `kSine` only; div 16 gives a pendulum wave that realigns every 16 swings |
| Warp | bends a colour wave along the strip (Aurora Curtain, Lava) | warpAmp 300–900 |
| `fMirror` | mirror around the middle (Kaleidoscope, Spectrum Zoom) | — |
| Trail / smooth temporal modes | tails behind moving light; soft change between frames | trail 50–200 ms half-life |
| White highlight | white glints where the colour is bright, with its own ripple (Glimmer, Lighthouse core) | hiThr 100–150 |

Limits found while building:

- Saw-shaped dot positions jump from end to start; the dot-span code then draws a line across the whole strip. Use sine or triangle dot paths only.
- Threshold without `lStretch` dims the peak to 255 − thr (reason for the new flag; old presets unchanged).
- `arg` is one number per layer: square duty, heartbeat decay and dot width cannot be set separately.
- Very fine waves (step above ~15000 per LED) alias on 144 LEDs: Silk uses that on purpose; elsewhere avoid it.
- The effect count is now 128; the effect mask grew to 192 bits (`scene.h` `kMaxEffects`, `fx.cpp` static_assert).

### Events and suites (0.5.0-new.3)

| Feature | Where | What it does |
|---|---|---|
| Layer events | `Layer.evGapMin`, `evGapMax` (s), `evLen` (ms) | The layer shows only during events of `evLen` ms, a random `evGapMin..evGapMax` s apart. Each event draws the layer's `R()` numbers anew (place, size, colour) and restarts its dots. The first event comes after half a gap. |
| Envelope | `lFlash` | Without it an event swells in and out (sine bump). With it the event starts at full brightness and falls quadratically, like lightning or a splash. |
| Growth | `lGrow` | The threshold opens from 255 down to `thr` over the event, so the lit part grows out of its peak (a drop spreading, a flower opening). |
| Suites | `harm::suite(fx, acts, count, fadeMs)`, `Act{preset, sec}` | Plays presets in turn, each for `sec` seconds of effect time, cross-fading `fadeMs` into the next; the last returns to the first. Memory: two engine states plus one spare frame (about 3.3 KB of the 4 KB arena at 600 LEDs). |
| Still presets | automatic | `kPlain` temporal mode, no sine parameter, no speed, no drifting warp, no dots, no events → `fx.still`. |

### Static effects and CPU

| Check | Result |
|---|---|
| Did unchanged frames already skip the LED send? | Yes: `output::show` hashes the frame and skips `bus->Show()` when nothing changed. But the effect, the colour conversion and the hash still ran every frame. |
| What changed | `Fx.still` (set by the effect) → `Scene::render` skips the effect and returns false → `app::loop` skips `output::show`. It draws again on intensity, palette, LED count, brightness, power fade, glitter or a reset of the output. |
| Does the engine compute parameters an effect does not use? | Mostly no: the second colour wave, highlight, tint, floor and temporal modes are already skipped when unset. Parameter evaluation is about 1 % of a frame (perf), so caching it is not worth the code. Time goes to per-LED work. |
| Per-LED work cut | A layer whose colour is flat along the strip computes it once; `kHue` no longer computes brightness twice. |

Timing on the PC build, 300 LEDs, ns per frame (the ESP8266 is roughly 30–60× slower):

| Effect | Before | After |
|---|---|---|
| Prism | 13 931 | 8 837 |
| Still Gradient | 977 | ~520, then 0 (skipped) |
| Bulb String | 224 | 153, then 0 (skipped) |
| New: Shooting Stars / Blossom / Thunderstorm / Weather / Evening Story / Slow Medley | — | 12 743 / 6 015 / 5 829 / 4 805 / 3 527 / 1 371 |

## The effects

Slider range and speed cap are in % of the page slider (`effects_tune.def`: `TUNE(id, speed lo, speed hi, effect lo, effect hi)`).

### Still light — for the special tab

| Effect (id) | What it shows | Over time | Slider | Good range | Speed cap | Palette | My view |
|---|---|---|---|---|---|---|---|
| Still Gradient (`stillgrad`) | The palette laid once along the strip, not moving. Effect = how many times it repeats (0 % one colour, 100 % ~3 rainbows). | Static. | Stretch | 15–100 % | 100 % | rainbow | keep |
| Bulb String (`bulbs`) | Old-style Christmas bulbs: clean palette colours, 1 LED each by default; Effect 100 % makes 4-LED blocks. | Static. | Bulb group | 75–100 % | 100 % | c9_new | keep |
| Ember Glow (`ember`) | Whole strip glows deep red/orange and slowly breathes, with dark ripples across it. | Breath every 3–5 s; the colour drifts through the palette in ~1 min. | Breath depth | 20–100 % | 70 % | fire | keep |

### Long and slow waves

| Effect (id) | What it shows | Over time | Slider | Good range | Speed cap | Palette | My view |
|---|---|---|---|---|---|---|---|
| Slow Tide (`tide`) | One palette wave 2–5 strips long creeping 3–7 LEDs a second; at a time you see only part of the rainbow. | Random length, speed (12–24 LEDs/s) and direction per start; one colour cycle passes in 15–60 s. | Length | 0–70 % | 100 % | rainbow | keep |
| Deep Swell (`swell`) | A 3-strip colour wave under a 1.5-strip light swell moving the other way: sea under waves. | The two drift against each other; the picture never repeats exactly. | Length | 0–100 % | 100 % | breeze | keep |
| Sway (`sway`) | A still gradient that slides left and right like a hanging chain in wind. | One swing every 15 s. | Stretch | 20–100 % | 85 % | party | keep |
| Day and Night (`daynight`) | Two very long, very slow waves: bright warm 'day' regions and dark 'night' regions passing along the strip. | Colour cycle ~26 s, light cycle ~15 s; the mix repeats only after several minutes. | Night depth | 0–100 % | 100 % | sunset | keep |

### Patterns

| Effect (id) | What it shows | Over time | Slider | Good range | Speed cap | Palette | My view |
|---|---|---|---|---|---|---|---|
| Tartan (`tartan`) | Red–white–green blocks crossed by slowly moving dark stripes: a woven scarf. | Blocks (~3 LEDs/s) and dark stripes drift in opposite directions. | Stripe depth | 30–100 % | 100 % | rgw | keep |
| Melt (`melt`) | A gradient that melts between soft colour flow and hard colour blocks. | Flows ~3 LEDs/s; soft → hard → soft every ~40 s. | Blocks | 0–100 % | 100 % | party | keep |
| Stained Glass (`stained`) | Clean colour panes whose borders shift as two waves cross: church window in moving light. | Panes merge, split and drift continuously. | Pane size | 25–100 % | 100 % | c9_new | keep |
| Kaleidoscope (`kaleido`) | Symmetric pattern from the middle out, coloured blobs with dark gaps. | Blobs breathe and swap; mirror always symmetric. | Blob size | 20–100 % | 85 % | party | keep |
| Silk (`silk`) | Red–white gradient with a fine shimmering sheen, like light on silk. | Sheen slides fast, the colour flows in ~10 s. Fine stripes may flicker on the real strip. | Sheen depth | 0–100 % | 85 % | rewhi | maybe |
| Spectrum Zoom (`zoom`) | Rainbow rings that grow out of the centre and then shrink back: a zoom lens. | One zoom in-out every 30 s. | Zoom | 0–100 % | 85 % | rainbow | keep |

### Light that moves

| Effect (id) | What it shows | Over time | Slider | Good range | Speed cap | Palette | My view |
|---|---|---|---|---|---|---|---|
| Pendulum Wave (`pendulum`) | 8 coloured dots swing like pendulums of slightly different length: they start together, fan out into waves and snakes, and line up again. | The whole dance repeats every 64 s. | Trail | 0–60 % | 70 % | rainbow | keep |
| Harp String (`harp`) | A standing wave: bright knots on dark nodes that vibrate in place, like a plucked string. | String 'length' changes over ~6 min, so the number of knots changes. | Length | 20–100 % | 60 % | icefire | keep |
| Moire (`moire`) | Two fine waves slightly out of step create big slow beat patterns between them. | Steady; the beat pattern travels. | Ripple size | 0–100 % | 60 % | rainbow | keep |
| Heartline (`heartline`) | Double heartbeats (lub-dub) travel along the strip like a cardiogram, each with a fading tail. | One double beat every 1.5 s; colour drifts slowly. | Tail | 30–100 % | 60 % | fire | keep |
| Searchlights (`searchlight`) | Two wide soft beams sweep the strip back and forth, crossing each other. | Sweeps of 14 s and 18.5 s: crossings shift, the pair repeats every ~4 min. | Beam width | 15–90 % | 85 % | icefire | keep |
| Lighthouse (`lighthouse`) | One beam sweeps the whole strip every 4 s over a dim warm glow, with a white-hot centre. | Steady sweep; colour drifts. | Beam width | 15–100 % | 60 % | sunset | keep |
| Helix (`helix`) | Two families of thin lines run in opposite directions and cross: a DNA twist. | Steady. | Spacing | 15–100 % | 60 % | party | keep |
| Passing Trains (`trains`) | Two trains of coloured cars pass through each other in opposite directions; where they overlap colours add. | Steady. | Car length | 20–80 % | 60 % | c9_new | keep |
| Marquee (`marquee`) | Theatre marquee chase: every third bulb lit, chasing fast, each lit bulb its own colour. | Steady fast chase. Close to the existing Theater effects. | Unlit glow | 0–80 % | 60 % | c9_new | maybe |
| Prism (`prism`) | Red, green and blue light waves of different lengths cross; where they meet they mix into white, cyan, magenta, yellow. | Wave lengths drift over 8–11 min: the mix almost never repeats. | Wave length | 0–100 % | 60 % | rainbow | keep |

### Textures

| Effect (id) | What it shows | Over time | Slider | Good range | Speed cap | Palette | My view |
|---|---|---|---|---|---|---|---|
| Lava Lamp (`lava`) | Yellow-orange blobs float in dark red, swell, split and merge: a lava lamp. | Blobs rise and sink every 10–13 s; the picture repeats only after hours. | Glow | 30–100 % | 100 % | fire | keep |
| Aurora Curtain (`curtain`) | A folded green–violet curtain whose folds bend and ripple. | Folds ripple and drift; light swells pass every ~5 s. | Fold size | 20–100 % | 100 % | aurora | keep |
| Glimmer (`glimmer`) | A cool cyan flow with white glints running over it. | Glints flow and pulse; steady. | Glints | 0–100 % | 70 % | breeze | keep |

### Long stories — slow change of several parameters

| Effect (id) | What it shows | Over time | Slider | Good range | Speed cap | Palette | My view |
|---|---|---|---|---|---|---|---|
| Daydream (`daydream`) | Six parameters each drift on their own slow sine (2–5 min): waves thicken, thin, reverse, fade. | Never repeats in practice (common period of hours). | Wave size | 15–100 % | 85 % | party | keep |
| Surprise (`surprise`) | Every start draws a new random picture: wave length, speed, direction, smooth or banded, dim or bright. | The preview shows 4 different starts, 15 s each. | — | 0–100 % | 60 % | rainbow | maybe |

### Events — something happens now and then (0.5.0-new.3)

| Effect (id) | What it shows | Over time | Slider | Good range | Speed cap | Palette | My view |
|---|---|---|---|---|---|---|---|
| Thunderstorm (`storm`) | Dark clouds drifting; lightning lights part of the sky for a moment, sometimes a second flash elsewhere. | Flashes 3–17 s apart, each in a new place and size. | Cloud size | 0–100 % | 100 % | blue | keep |
| Shooting Stars (`meteors`) | A faint star field; a star shoots across the whole strip in under 2 s, either way, with a fading tail. | One every 3–20 s. | Faint stars | 0–100 % | 85 % | april_night | keep |
| Fireflies (`fireflies`) | A dark meadow; small yellow-green lights glow up here and there and fade, drifting a little. | Three fireflies, each every 1–7 s. | Meadow light | 30–100 % (0 % is black) | 100 % | greens | keep |
| Gusts (`gusts`) | A calm palette drifting; a bright swell rolls across the strip twice, then calm again. | Every 4–12 s. | Gust length | 0–100 % | 100 % | breeze | maybe |
| Sunbreak (`sunbreak`) | A grey-blue overcast sky; a warm beam of sun breaks through, slowly widens and fades (9 s). | Every 6–20 s, in a new place. | Beam width | 20–100 % | 100 % | ice | keep |
| Raindrops (`raindrops`) | A dim wet glow; drops splash and spread as they fade. | Three drop layers, 0–4 s apart. | Splash size | 30–100 % | 100 % | blue | keep |
| Blossom (`blossom`) | Flowers of palette colours open on a dark strip, glow and close (5–7 s each). | Four flowers at a time, each in its own place. | Flower size | 0–100 % | 100 % | pastel | keep |

### Suites — several looks in turn (0.5.0-new.3)

| Effect (id) | Acts (seconds) | Cross-fade | Slider | Palette | My view |
|---|---|---|---|---|---|
| Evening Story (`evening`) | sunset glow (70) → violet dusk with glints (60) → night with shooting stars (90) → pink-gold dawn (60) | 10 s | Wave size | own colours | keep |
| Weather (`weather`) | clear sky (60) → wind with gusts (45) → thunderstorm (60) → rain (45) → rainbow (40) | 8 s | Cloud size | own colours | keep |
| Slow Medley (`medley`) | Slow Tide → Silk → Melt → Daydream, 150 s each | 15 s | Size (each act's own) | sunset | maybe |

## How it was measured

- Recorder: the real effect code built natively, 144 LEDs, every frame written as raw RGB; time maps are one row per frame step.
- Effect-slider sweep: 0/25/50/75/100 % at default speed, 30 s each; speed sweep at 0 and 100 % with Effect 25 and 75 %.
- Long-period check: 10-minute time maps at one row per second (the pictures on the review page).
- Tests: `pio test -e native` passes (test_effects incl. tags and TUNE lines, test_metrics). Chip build: flash 596 KB of 958 KB, RAM 54 %. Flashed to papa.local as 0.5.0-new.2.

- Motion check (0.5.0-new.2): 14 effects looked static at the default speed (Dmitry, review page). Their speeds were raised 3–10× until every moving effect shifts visibly within a few seconds; at 100 % speed the frame-to-frame change stays below Pendulum Wave's default.

- 0.5.0-new.3: new effects recorded at 2 fps over 60 s (events) and one row per 5 s over 10 minutes (suites); Effect slider at 0 and 100 %, speed at 100 %. Unit tests added: `test_still_flag`, `test_scene_still_skips`, `test_events_and_suites_change`.

## Open points

- Level tags (1–3) in the registry are my estimate, not measured by test_metrics thresholds.
- Act presets of a suite are not separate effects; a suite's Effect slider is applied by each act in its own way.
- Silk and Marquee are the weakest (fine stripes may flicker on the real strip; Marquee is close to the existing Theater chase).
