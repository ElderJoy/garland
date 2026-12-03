# Harmonic engine — analysis and proposal (2026-12-03)

## Summary

Your four principles describe Gradient, Long Waves, Colorwaves and Pride, with two additions:

- **wave shape** — Gradient wraps the palette, Colorwaves walks it there and back, and the "clean" mode of Long Waves shows solid bands;
- **colour-brightness coupling** — Colorwaves' dark bands are separate from its colour, while Lake and Plasma darken wherever the colour index is low.

With seven more principles, one engine can play about 18 of the 52 regular effects (sound effects not counted). The other effects run on random events or physics: twinkles, fireworks, fire, drips and the story effects. The engine cannot play them and should not try.

Proposal: one effect function, `fxHarmonic`, driven by a small table of numbers per effect, a "preset". Each current wave effect becomes a preset of about 60–100 bytes in place of its own code. A new effect then means a new preset, with no new code. A "Harmonic random" preset can generate fresh parameters on every start.

First step (recommended): build the engine, then add presets for the four Sim 01 effects plus Lake and Plasma. Flash them beside the originals in one review group so you can compare.

---

## 1. Your principles, checked against the code

| Principle | Gradient | Long Waves | Colorwaves | Pride |
|---|---|---|---|---|
| Palette spread (LEDs per palette) | yes, n/1…n/8 | yes, 50–100 × stretch | yes, breathes 60–300 | yes, breathes 1–3000 |
| Palette movement (direction, speed) | constant | constant, random direction | speed breathes (beatsin 147) | same |
| Glows (length, range, direction, speed) | none (glow 0) | triangle, 50–100 %, random speed ±4–8 | sin², depth breathes 96–224, length breathes | same |
| Params change by sine | no | no | 6 sines, periods 87/113/147/203/341/400 | same |
| **Wave shape** (not in your list) | sawtooth: palette wraps | sawtooth, or solid bands 1 start in 5 | **triangle: palette there and back** | sawtooth over the hue wheel |
| Random settings at start | no | length, speed, direction, bands | no | no |
| Smoothing between frames | no | no | 50 % toward the new frame | 25 % |

Sources: `src/fx/effects/fx_basic.cpp:9`, `legacy_waves.cpp:92`, `b1_colorwaves.cpp:7`, `b1_pride.cpp:20`.

Your example holds: with the glow at 0 %, Long Waves becomes Gradient. Colorwaves with the Rainbow palette and wider sines becomes Pride.

## 2. Principles your list is missing

1. **Wave shape.** It applies to colour and to brightness: sine, sin² (Colorwaves glow), triangle (Long Waves glow, Colorwaves colour), sawtooth (Gradient colour, Wave Comets tail), square bands with a duty (Tri-colour Chase, "clean" bands), and a pulse with decay (Heartbeat). The shape changes the look more than any other parameter.
2. **Drift or swing.** Movement either keeps going or swings back and forth:
   - drift: position is the sum of speed over time, so a speed change never makes a jump (Colorwaves, Gradient);
   - swing: position is a sine of time (Sinelon's dot, Plasma's two phases).
3. **Colour-brightness coupling.** Brightness can follow the colour index, as in Lake and Plasma: LEDs at the low end of the palette go dark, so dark troughs always have the same colour. With no coupling, glows are independent of colour, as in Colorwaves.
4. **Contrast curve and threshold.**
   - The curve (gamma) sets how sharp the glow is: sin vs sin².
   - A threshold cuts the bottom of a glow to black (Lake). Above a threshold, highlights add white (Pacifica's whitecaps).
5. **Several layers and a blend mode.** Plasma has two colour waves. Pacifica has four layers, each with its own palette, speed and size. Cross Waves has two waves running in opposite directions. Blend modes: average, add, or the brighter of the two ("max", Cross Waves 2).
6. **Sines with unrelated periods.** Colorwaves uses six sines with periods 87, 113, 147, 203, 341 and 400 (FastLED beatsin88 units). They never line up, so the picture never repeats in a way the eye notices. If all sines share one period, the effect visibly loops every few seconds.
7. **Persistence.** The previous frame fades instead of being erased. This gives trails: Sinelon, Larson and Juggle are narrow glows (one LED wide, 100 % depth) moving over persistence.
8. **Symmetry.** Mirror around the centre, or reverse.
9. **Random start within ranges.** Long Waves draws its length, speed and direction on each start, so it looks different every time. The engine takes a range per parameter, with a fixed value as the special case.

Your range "10 to 1000 LEDs" works: on 144 LEDs, 1000 shows a slice of the palette. Add **infinite**: the whole strip in one colour, giving Solid, Glow and Heartbeat.

## 3. The engine

```
Preset (PROGMEM, ~60–100 bytes)
  layers[1..4], blend: avg | add | max
  layer:
    colour:     shape, length L, motion drift|swing, speed, palette (scene or own)
    brightness: shape, length, depth, duty (width of a lit part), gamma, motion, speed
                coupling: none | follows colour index
    threshold / white highlight
  global: persistence (trail), smoothing, mirror, reverse
  every number = { base, sine amplitude, sine period }  or a random range at start
  sliders: which parameter Speed and Effect move
```

Per LED and frame: for each layer, compute the colour index, look up the palette, compute brightness, then blend the layers. After that, apply threshold, smoothing and persistence. All of it uses the 8-bit sine tables that exist now (`m8::sin8`, `beatsin88`). Pacifica already does four layers per LED per frame on this chip, so the cost fits (medium certainty — not yet measured for the engine).

Gains:
- One piece of code in place of about 15 effect bodies. Correction (2026-12-04, measured): while the originals stay in the build it does not save flash; engine plus 16 presets cost about 9.4 KB. A saving appears only once the original effect code is deleted.
- A new effect is a new preset.
- "Harmonic random" draws a fresh preset on each start, an endless supply of calm variations.
- The same Speed and Effect slider meanings across all wave effects.

Cost: the presets reproduce each look, not each pixel. Each effect gets a side-by-side check on the garland, the same way as the Sim groups.

## 4. Which effects the engine can play

| Effect | Fit | How |
|---|---|---|
| Solid | full | L = infinite, no glow |
| Gradient | full | sawtooth colour, drift, no glow |
| Long Waves | full | sawtooth colour, triangle glow 50 %, random start |
| Short Waves | full | same, shorter, triangle fade to black |
| Wave Comets | full | sawtooth glow at 100 % depth = comet tail |
| Colorwaves | full | triangle colour, sin² glow, 6 sines |
| Pride | full | Rainbow palette, Colorwaves with wider sines |
| Plasma | full | two colour layers (swing), coupled brightness |
| Lake | full | two colour layers, coupled brightness + threshold |
| Pacifica | full | four layers, own palettes, add blend, white highlight |
| Glow (Legacy) | most | L = infinite, colour drift, glow ripple; random white flashes are left out |
| Heartbeat | full | L = strip, global brightness with pulse-and-decay shape |
| Tri-colour Chase | full | square bands, 3 colours, stepped drift |
| Sinelon | full | one narrow glow, swing, persistence |
| Larson Scanner | full | narrow glow, triangle swing, persistence |
| Juggle | full | 8 narrow glows, swing at 8 unrelated periods, persistence |
| Cross Waves 1 and 2 | most | two layers, opposite directions, avg or max; the "wave grows in from one end" start is left out |
| Railway | full | square bands of 2 colours, brightness swapped by a sine |
| Noise | partly | needs a "noise" shape beside sine: smooth random instead of periodic |
| Dancing Shadows, Aurora | partly | spots that drift and swell; their random birth and death is left out |
| Twinkles, Fairy, Stars, Fireworks, Fire, Drip, Popcorn, Ripple, stories (Woodcock, Tennis, Cat & Mouse…) | no | random events, physics or characters |

## 5. Plan

1. Engine plus presets for Gradient, Long Waves, Colorwaves, Pride, Lake and Plasma. Ship them as review group "H01" beside the originals, with names like `Harm - Colorwaves`. Check the size difference on the build.
2. You compare them on the garland. Where a preset matches, the original effect code is deleted and its id points to the preset. Ids stay, so saved settings keep working.
3. The remaining "full" rows, then "Harmonic random".
4. Optional, later: a web page editor where you move the principles' sliders live and save the result as a new preset.
