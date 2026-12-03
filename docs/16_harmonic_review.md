# Harmonic engine review: code, and 16 copies against their originals (2026-12-04)

Build reviewed: 0.5.0-review.5, branch `fx-review`, commit ffc56ef.
Engine: `src/fx/effects/harmonic.cpp`, `src/fx/harmonic.h`. Presets: `src/fx/effects/harm_presets.cpp`.

## Summary

**Engine code**
- No memory faults and no crashes. About 1.14 million frames ran under the address and undefined-behaviour sanitizers, covering strip lengths 1–600, all 36 palettes, every Effect value, frame steps 0–100 ms, and test presets that combine every feature.
- Stack peak is about 1.65 KB of the 4 KB the chip gives the main loop.
- Effect state takes 572 of its 4096 bytes.

**Engine bugs** (none crash, all visible)
1. In one-colour-per-wave mode, every band changes colour at once after 32–119 minutes of continuous play.
2. Effects with a trail: the faint end of the trail is shorter at a higher frame rate.
3. A dot that jumps several LEDs in one frame lights all of them at full brightness.
4. On a palette with fewer colours than an effect needs, Railway and Tri-colour stand still. The originals fill the missing colours with black.

**The 16 copies against their originals**

| Verdict | Effects | Why |
|---|---|---|
| Copy better (8) | Long Waves, Short Waves, Wave Comets, Plasma, Lake, Pacifica, Heartbeat, Juggle | The originals move in whole-LED ticks or coarse 8-bit phase steps, lose speed to rounding, or leave holes. The copies move continuously. |
| Equal (7) | Solid, Gradient, Colorwaves, Pride, Railway, Sinelon, Larson | Only rounding, a one-LED shift, or a start position differs |
| Original better (1) | Tri-colour Chase | The copy runs the opposite way and gets uneven block widths when the Effect slider moves off default |

**Your guess holds.** Where an effect is periodic motion, a clean harmonic description is more correct than the originals' hand-written stepping. Eight originals carry stepping, rounding or frame-rate artefacts that the copies do not have. Where the copy is worse, the cause is a preset number or one of the four engine bugs above, not the harmonic idea.

**Fixes applied in 0.5.0-review.6** (section 6): all 10 items of the fix plan, plus exact Juggle dot speeds. Re-measured against the originals, Tri-colour Chase is now equal to its original, and the four engine bugs are gone. The copies are now equal or better on every measured point. papa runs this build.

---

## 1. Verdict per effect

"Max step" is the largest change of one LED between two frames, as the sum of R, G and B (0–765). Lower means smoother. "Still frames" are frames where nothing moves although the effect is in motion.

| # | Effect | Idea | Main difference | Visible? | More correct |
|---|---|---|---|---|---|
| 1 | Solid | One colour walking through the palette | none; frames are byte-identical | no | equal |
| 2 | Gradient | Palette stretched along the strip, scrolling | the copy's Effect slider changes the stretch smoothly (1–9 repeats); the original jumps in 8 steps | only while moving the slider | copy (slider) |
| 3 | Long Waves | Long palette run drifting, gentle ripple, bands 1 start in 5 | the original moves in whole LEDs on 23 ms ticks (29.7 % still frames); the copy's band width depends on the palette; the copy is 5 % too fast | ticking up close; bands only on non-7-colour palettes | copy (motion), original (band width, speed) |
| 4 | Short Waves | Short waves scrolling, fading at their edges | the original ticks (64.6 % still frames, max step 177 against 103); the copy is 5 % too fast | yes, the original visibly ticks | copy |
| 5 | Wave Comets | Comet trains, bright head, linear tail | the original ticks (62 % still frames); the copy is 5 % too fast | yes | copy |
| 6 | Colorwaves | Half palette there and back, breathing sin² bands | picture shifted by one LED | no | equal |
| 7 | Pride | Colorwaves on the hue wheel | picture shifted by one LED | no | equal |
| 8 | Plasma | Two swinging waves summed, dark dips | the original moves in coarse 8-bit phase steps (47 % still frames against 1.6 %); the copy lost the original's random choice of two swing speeds | small | copy (motion), original (variety) |
| 9 | Lake | Two waves swinging in place, troughs cut dark | the original's 8-bit phase steps (max step 38 against 24) | slightly | copy |
| 10 | Pacifica | Four layers of ocean waves with whitecaps | the original loses 3–12 % of its speed to rounding, more at low speed; the copy has a simpler speed rhythm and a fixed bunching depth | barely | copy overall |
| 11 | Heartbeat | Lub-dub pulse at 56 bpm with decay | the original decays in a 24 ms staircase and its tempo drifts 0.8 % slow | slightly | copy |
| 12 | Tri-colour Chase | Three-colour blocks stepping along | the copy runs the **opposite way**; off-default Effect values give uneven block widths; a one-colour palette freezes it | yes | **original** |
| 13 | Railway | Neighbours swap two colours with a cross-fade | a one-colour palette freezes the copy (the original swaps with black) | that palette only | equal |
| 14 | Sinelon | One dot swinging on a sine, with a trail | the copy's faint tail depends on the frame rate | slightly | equal |
| 15 | Larson | Dot sweeping end to end, long trail | the copy starts at the other end; its trail is 17 % shorter on purpose | first second only | equal |
| 16 | Juggle | Eight dots at unrelated rates with short trails | the original leaves about 4 dark holes per frame at top speed; the copy leaves none | yes at speed | copy |

## 2. Why the copies are often more correct

Each effect's idea is smooth periodic motion. The originals approximate it in ways that leak steps:

| Original's approximation | Effects | What you see | Copy |
|---|---|---|---|
| Whole-LED movement on fixed 23 ms ticks | Long Waves, Short Waves, Wave Comets | 30–65 % of frames still, then a catch-up jump | continuous position, moves every frame |
| 8-bit phase (256 steps per cycle) for slow swings | Plasma, Lake | swing advances in visible notches | 16-bit phase |
| Per-frame truncated speed | Pacifica | 3–12 % slower than designed; the loss changes with frame rate | exact accumulation |
| Multiply-per-tick decay, beat re-armed on the next frame | Heartbeat | brightness staircase; tempo 0.8 % slow | continuous decay on the clock |
| One LED per dot per frame | Juggle | holes at speed | dot drawn across its whole path |

All of these come from one design choice. The copy keeps time and position as continuous phases and draws whatever the current frame time needs. The originals count steps and round at every step.

## 3. Where the original is more correct

| Issue | Effects | Cause | Fix |
|---|---|---|---|
| Runs the opposite way | Tri-colour | speed sign in the preset (`harm_presets.cpp:107`) | `.speed = K(-329)` |
| Uneven block widths off the default Effect | Tri-colour | the slider scales the phase step, so a block is a fraction of LEDs | round the band cycle to whole LEDs × colours (engine option) |
| Missing colours not padded with black | Tri-colour, Railway | the band count is capped at the palette's clean colours (`harmonic.cpp:336`) | pad bands up to `cap` with black, as the originals' `distinctColours` does |
| Starts at the other end | Larson | phase 0 starts at LED 0 | `.b.offset = K(-32768)` |
| Speed 5 % fast | the three Waves | the original draws 5–14 tenths of an LED per tick (mean 0.95), not 5–15 | speed `R(2174, 6087, 2)` |
| Band width depends on the palette | Long Waves (band starts) | a band is the palette cycle ÷ colour count, not a fixed length | band index from the wave length, not from the colour count |
| Random swing speed lost | Plasma | a preset number cannot randomise a sine's rate | engine feature: a random rate per start; or keep the calmer fixed rate |
| Faint trail tail depends on frame rate | Sinelon, Larson, Juggle | the trail fades once per frame and rounds down each time (`harmonic.cpp:374-378`) | fade on a fixed 16–20 ms grid, as the originals do |

## 4. Engine review

### Bugs

| # | Finding | Cause → effect | Proof | Fix |
|---|---|---|---|---|
| F1 | Band colours all change at once after 32–119 min | In one-colour-per-wave mode, the band index is a 32-bit counter divided by (colours × 65 536). The counter wraps at 2³², and with 7 colours that is not a whole number of band cycles, so every band jumps. | Short Waves seed 6: 54 LEDs jump in one frame at 32 min, against 0 normally | keep that counter reduced modulo the band cycle |
| E1 | Faint trail end depends on frame rate | One rounding-down fade per frame: more frames, more rounding | Sinelon faint-tail LEDs 33 / 38 / 44 at 10 / 20 / 40 ms frames; original 41 at all three | fade on a fixed time grid |
| E2 | A fast dot's whole jump is drawn at full brightness | The span from the previous to the new position gets one colour, with no decay along it | Juggle at top speed: +33 % light from 10 to 40 ms frames | grade brightness along the span |
| E3 | Missing palette colours not padded | see section 3 | code `harmonic.cpp:336` | pad with black |
| E4 | Juggle dot speeds slightly off | each dot's speed ratio is rounded down before the time multiply | dots 1–5 run 0.11–0.95 % slow; invisible | keep the remainder |

### Latent traps, no current preset hits them

- **F4:** an effect-wide "random once per start" number (trail half-life, highlight threshold) would come out the same on every start, because it uses seed 0 (`harmonic.cpp:350`).
- **F5:** a layer that both reverses at random and has a warp would not show a true mirror image.
- **F6:** an Effect-slider offset of −128 divides by zero.
- **F7:** dots ignore the low-brightness, threshold and reverse settings. One parameter serves as square-wave duty, heartbeat decay and dot width at once.

Fix for all four: document them in `harmonic.h`, plus a clamp for F6.

### Memory: no problems

| Item | Use | Limit |
|---|---|---|
| Stack, engine peak | about 1.65 KB (`run` 1328 B, `layerChunk` 256 B) | 4 KB loop stack |
| Effect state | 572 B | 4096 B |
| Flash, engine + 16 presets | about 9.4 KB | image at 61 % of the update slot |

- The raw buffers filled from flash are valid: `Layer` is trivially copyable.
- No out-of-bounds or uninitialised reads were found by reading the code; the sanitizers confirm it.
- **Not measured:** the real free stack on the chip. A one-line log of the free stack would settle it.

### Speed: what is left

On the chip, the 16 copies take 2.90 ms per frame together, against 2.63 ms for the originals. The heaviest is Pacifica at 1.11 ms of a 20 ms frame.

| Item | Cost | Verdict |
|---|---|---|
| One software divide per LED in one-colour-per-wave mode | 144 divides per frame | do it with the F1 fix (add-and-compare instead) |
| 64-bit divides for a speed value only two effects read | 5–10 per frame; likely most of the ~25 µs fixed cost | do it |
| Edge reciprocal computed for layers without bands | 1 divide per layer per frame | trivial guard |
| Faster colour conversion, palette lookup, trail fade | the originals pay the same | not worth it |
| Speed-over-size compilation of the engine | +1.6 KB flash | keep while flash allows |

## 5. Fix plan

| # | Change | Where | Fixes | Size |
|---|---|---|---|---|
| 1 | Tri-colour reversed: `K(-329)` | preset | runs the right way | 1 line |
| 2 | Larson from the far end: `.b.offset = K(-32768)` | preset | start position | 1 line |
| 3 | Waves speed `R(2174, 6087, 2)` | 3 presets | 5 % too fast | 3 lines |
| 4 | Band counter kept modulo the band cycle; add-and-compare instead of divide | engine | F1, and 144 divides | ~10 lines |
| 5 | Pad bands to `cap` with black | engine | Tri-colour and Railway on small palettes | ~5 lines |
| 6 | Trail fade on a fixed 16 ms grid | engine | E1 | ~5 lines |
| 7 | Grade dot span brightness | engine | E2 | ~10 lines |
| 8 | Skip unused 64-bit divides; guard edge reciprocal | engine | fixed cost | ~5 lines |
| 9 | Whole-LED band cycles option for Tri-colour | engine + preset | uneven blocks | ~10 lines |
| 10 | Document F4–F7 | header | future traps | comments |

Left out on purpose:
- Plasma's random swing speed (needs a new preset feature; the fixed speed is the calmer variant).
- Long Waves' band width on non-Rainbow palettes (needs a new band mode; Rainbow is the default palette).
- Pacifica's breathing warp depth (barely visible).

Items 3, 6 and 7 change the output on purpose, so the copies are no longer checked for identical frames against the previous build. They are checked against the originals with the metrics in section 6.

## 6. After the fixes (0.5.0-review.6, 2026-12-04)

All 10 fix-plan items are in, plus E4 (each dot keeps the remainder of its speed ratio, so Juggle's dot speeds are exact). The same recordings and metrics as before were re-run on the fixed copies; the originals did not change.

| Check | Original | Copy before | Copy now |
|---|---|---|---|
| Tri-colour direction (shift over 0.8 s) | +2/+3 LEDs | −2/−3 | **+2/+3** |
| Tri-colour block width at Effect 16 / 64 / 128 / 255 | 2 / 5 / 9 / 16 | fractional | **2 / 5 / 9 / 16** |
| Railway on a one-colour palette | moves, swaps with black | stands still | **moves, 72 black LEDs, like the original** |
| Tri-colour on a one-colour palette | moves, 2 of 3 blocks black | stands still | **moves, 2 of 3 blocks black** |
| Larson first frames, brightest LED | 143 → 116 | 1 → 30 | **142 → 114** |
| Short Waves speed (LEDs/s, 30 seeds) | 19.9 | 21.8 | **20.1** |
| Wave Comets speed (LEDs/s) | 20.9 | 22.0 | **20.7** |
| Sinelon faint tail (LEDs lit) at 10 / 20 / 40 ms frames | 40.7 / 40.8 / 41.1 | 32.9 / 38.4 / 43.5 | **40.6 / 40.7 / 40.3** |
| Larson faint tail at 10 / 20 / 40 ms frames | 110 / 111 / 110 | 96 / 96 / 109 | **107 / 107 / 107** |
| Larson bright part (LEDs above 40) | 79 | 75 | **80** |
| Juggle light energy at top speed, 10 / 20 / 40 ms frames | 44 / 36 / 26, with holes | 50 / 56 / 67 | **51 / 51 / 44**, no holes |
| Band colours after 130 min of play (worst LEDs jumping per frame) | n/a | 23–54 at the wrap | **0–6, the normal level, for all 130 min** |

- **Tests:** native tests pass (test_effects and test_metrics). The two sanitizer sweeps ran 1.14 million frames clean.
- **Smoothness unchanged:** the largest per-LED change between frames was measured over 60 s × 3 seeds for all 16 pairs. No copy got worse, and every copy is at or below its original.
- **Chip** (papa, 144 LEDs, 200 frames): the 16 copies take 2.87 ms per frame together. That was 2.90 ms before the fixes; the originals take 2.63 ms.
  - Juggle went from 64 to 78 µs, for its brightness grading along the span and its exact speeds.
  - Everything else stayed within ±3 µs.
- **Flash:** the image grew by 1.5 KB (61.3 % of the update slot).
- **Still open, on purpose:**
  - Plasma's random swing speed;
  - Long Waves' band width on palettes other than Rainbow;
  - Pacifica's breathing warp depth.

  See the list at the end of section 5.

## Method

- **Recorder:** the PC model of the garland, 144 LEDs. It records every frame, 20 s × 30 seeds per effect for effects 1–8 and 30 s at 10 / 20 / 40 ms frames for effects 9–16. Speed slider at default and at top. Effect sweep at values 0, 32, 64, 128, 192 and 255.
- **Metrics:** still frames, max and 99.9th-percentile per-LED step, motion shift, lit LEDs above brightness thresholds, light energy, holes per frame, band-mode starts.
- **Engine probe:** a test program that includes the engine source. It ran 1.14 million frames under AddressSanitizer and UndefinedBehaviorSanitizer, and drove the band counter to its wrap.
- **Chip figures:** the `/api/bench` request on papa (review build only), 200 frames per effect.
- **Stack and divides:** read from the chip's compiled object (prologues and libgcc call sites).
- **Raw material:** the working reports, with every `file:line` and number, are `engine.md`, `effects_a.md` and `effects_b.md` in the session's job folder. They are not kept in the repo.
