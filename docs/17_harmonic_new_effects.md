# New effects on the harmonic engine

## Summary

- 28 new effects built only from harmonic-engine presets (`src/fx/effects/harm_new.cpp`, registry `src/fx/effects_harmnew.def`). None of them is a copy of the 16 existing wave effects; those served only as a reference.
- Six groups: still light, long and slow waves, patterns, light that moves, textures, long stories (several parameters drift on unrelated slow sines, so the picture repeats only after hours).
- One engine change: the opt-in layer flag `lStretch` (a threshold that keeps full brightness). Without it a threshold of `thr` caps the peak at 255 − thr, so narrow beams came out dim.
- Every effect has a measured Effect-slider range and speed cap in `src/fx/effects_tune.def`, from sweeps of the slider at 0/25/50/75/100 % and the speed slider at 0, 50 and 100 %.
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
- The effect count is now 118 of the 128 the effect mask allows (`fx.cpp` static_assert).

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

## How it was measured

- Recorder: the real effect code built natively, 144 LEDs, every frame written as raw RGB; time maps are one row per frame step.
- Effect-slider sweep: 0/25/50/75/100 % at default speed, 30 s each; speed sweep at 0 and 100 % with Effect 25 and 75 %.
- Long-period check: 10-minute time maps at one row per second (the pictures on the review page).
- Tests: `pio test -e native` passes (test_effects incl. tags and TUNE lines, test_metrics). Chip build: flash 596 KB of 958 KB, RAM 54 %. Flashed to papa.local as 0.5.0-new.2.

- Motion check (0.5.0-new.2): 14 effects looked static at the default speed (Dmitry, review page). Their speeds were raised 3–10× until every moving effect shifts visibly within a few seconds; at 100 % speed the frame-to-frame change stays below Pendulum Wave's default.

## Open points

- Level tags (1–3) in the registry are my estimate, not measured by test_metrics thresholds.
- Silk and Marquee are the weakest (fine stripes may flicker on the real strip; Marquee is close to the existing Theater chase).
