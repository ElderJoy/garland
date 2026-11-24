## Summary

**Already done elsewhere.** About 30 playful 1-D effects exist in other projects. Many are in WLED. **ICU** shows two eyes that dart to a random spot and pause. **PacMan** has Pac-Man, four ghosts and power dots. The other WLED ones are **Chunchun** (birds), **Tetrix** (falling blocks stack up), **Washing Machine**, **Spinning Wheel** (wheel of fortune), **Ants**, **Morse Code** and **PS Hourglass**. A second group is 1-D games: TWANG / Line Wobbler (dungeon crawler), 1-D Pong, RGB Invaders and Paku Paku (1-D Pac-Man).

**What exists for eyes.** Everything found is the same "eyes appear, blink, fade" idea that we already have. Not one project moves the pupils inside the eye, widens or narrows the eye, or winks one eye.

**Not found:** cuckoo, bowling, cat and mouse, inchworm, snake, firefly, sleeping face.

**Proposed:** 12 new effects. The first to build: **Curious Eyes** (S-M), **Cat & Mouse** (S-M), **Inchworm** (S), **Squishy Ball** (S).

---

## 1. Existing effects found

How the links were checked (2026-11-24):
- **Pages:** each page returned HTTP 200 to `curl -L`.
- **YouTube:** each video's title came back from YouTube's oEmbed endpoint.
- **"unverified":** the site refused the automated fetch (hackster.io returns 403), so the page could not be checked.
- **WLED effects:** confirmed in the `wled/WLED` `main` source. The effect strings are in `wled00/FX.cpp`, and the user_fx usermod effects are in `usermods/user_fx/user_fx.cpp`. Both were downloaded on 2026-11-24.

"We have it?" compares against our `src/fx/effects*.def`.

| Name | Project | What it looks like | Description link | Video link | We have it? |
|---|---|---|---|---|---|
| Halloween Eyes (ID 82) | WLED | A pair of eyes fades in at a random spot, blinks briefly at random (or not at all), then turns off. A new pair then appears elsewhere. Reworked in PR #3501 ("A spookier version of Halloween Eyes", merged 2023-11-12) | https://kno.wled.ge/features/effects · rework: https://github.com/wled/WLED/pull/3501 | none found | **Yes** (`halloweeneyes`) |
| Blinking Halloween Eyes | Tweaking4All "LED strip effects" | A pair of red dots appears at a random spot, blinks, then fades out slowly | https://www.tweaking4all.com/hardware/arduino/adruino-led-strip-effects/ | MP4 on that site: https://www.tweaking4all.com/wp-content/uploads/2015/11/LEDEffect-HalloweenEyes.mp4 | **Yes** (same idea) |
| Creepy Halloween Eyes + explosion | Perigalacticon gist (Tweaking4All fork) | Eyes as above. A button triggers a burst ("explosion") on the strip | https://gist.github.com/perigalacticon/deabf497209566eed3a949c7c56b52d7 | none | Partly (no burst) |
| Random Spooky LED Eyes | Adafruit Learn (W. Earl, 2011); FastLED port by Chemdoc77 | Several pairs of eyes "peering from the darkness". Each pair runs its own blink state machine, so pairs blink out of phase | https://learn.adafruit.com/random-spooky-led-eyes/overview-and-materials · FastLED port: https://gist.github.com/chemdoc77/ed54e8892c54ec710bbe67ba2c14e028 | none | **Yes** (same idea) |
| Trinket / Gemma Blinky Eyes | Adafruit Learn | A fixed pair of LED eyes that blinks at random | https://learn.adafruit.com/trinket-gemma-blinky-eyes | none | Yes (same idea) |
| Spooky Halloween Creepy Eyes | wemustbegeeks.com | The Tweaking4All eyes, changed to show more pairs at once on a WS2812B strip | https://www.wemustbegeeks.com/spooky-halloween-creepy-eyes-arduino-led/ | none | Yes |
| Halloween Blinky Eyes | Hackster (dougal) / Particle forum | Pairs of eyes appear, blink a few times and disappear. The forum suggests sliding the eyes along the strip, but the demo keeps them still | https://community.particle.io/t/halloween-blinky-eyes/16065 · https://hackster.io/dougal/halloween-blinky-eyes-b230a3 (unverified, 403) | none | Yes |
| Spooky Eyes pumpkin | ESPHome / Home Assistant (3ATIVE VFX) | Animated eyes inside a pumpkin, driven by ESPHome | — | https://www.youtube.com/watch?v=vrzmGEdoSkc | Partly |
| Random blinking Halloween eyes | William Moser (Arduino) | Pairs of LEDs as eyes that blink at random | — | https://www.youtube.com/watch?v=nbWs9cv3cqM | Yes |
| Blinky Eyes 2D / Evil Eye 2D | Pixelblaze pattern (Debra Ansell; Jason Coon) | One eye with an outline, an iris that moves to the side and back, and timed blinks. Built for a round 2-D Fibonacci64 board, not a strip | https://gist.github.com/jasoncoon/435f8f52dce7fb5287b01de0faca4859 | linked in the gist (a Twitter post, unverified) | **No**: the closest model for "pupils move, eye narrows" |
| ICU (ID 58) | WLED | Two eyes half a strip apart dart together to a random spot, pause 0.5–1.5 s, then dart again | https://kno.wled.ge/features/effects (code: `mode_icu`, FX.cpp) | none found | **No** |
| PacMan (ID 151) | WLED (BobLoeffler68, PR #4891, merged 2025-12-14) | Yellow Pac-Man runs along the strip with 2–8 ghosts (red, purple, cyan, orange) behind him. When he eats a blinking power dot, the ghosts turn blue and he chases them back to the start, where they blink. Optional white dots ahead of him | https://github.com/wled/WLED/pull/4891 | the PR has an attached `PacMan.mp4` (URL not extracted, unverified) | **No** |
| Pacman animation | Adafruit CircuitPython LED Animation (port of the WLED effect) | Same as WLED PacMan: four coloured ghosts that turn blue, then blink near the start | https://docs.circuitpython.org/projects/led-animation/en/latest/examples.html | none | No |
| Paku Paku / 1D Chomper | ABA Games (browser game); Adafruit Learn port | One-dimensional Pac-Man: a corridor with 16 cookies, one ghost and a power cookie. One button reverses direction | https://abagames.itch.io/paku-paku · https://learn.adafruit.com/1d-chomper-tabletop-arcade-game/overview | https://www.youtube.com/watch?v=C8OBw5CkFmY | No (it is a game) |
| Ants | WLED user_fx usermod (PR #5109 closed; moved into user_fx by PR #5251) | Small "ants" walk along the strip and bump into each other. With "Gathering food" on, each ant carries a food dot and bounces at the ends | https://github.com/wled/WLED/pull/5251 · code: https://github.com/wled/WLED/blob/main/usermods/user_fx/user_fx.cpp | none | **No** |
| Chunchun (ID 111) | WLED (Aircoookie) | "Little pixel birds flying in a circle": dots swing in a pendulum motion, with short trails | https://kno.wled.ge/features/effects | none found | No |
| Tetrix (ID 44) | WLED | Blocks fall from the far end and stack up into a pile. When the strip is full, it clears and starts over | https://kno.wled.ge/features/effects | https://www.youtube.com/watch?v=BWElTXBMIVA | **No** |
| Washing Machine (ID 113) | WLED | A pattern spins, slows down, reverses direction, spins again | https://kno.wled.ge/features/effects | none found | No |
| Spinning Wheel | WLED user_fx | A wheel of fortune: it spins fast, slows down, wobbles, then stops on a block. Can start on demand ("Spin me!") | https://github.com/wled/WLED/blob/main/usermods/user_fx/user_fx.cpp | none | No |
| Morse Code | WLED | Blinks a text message in Morse code | https://kno.wled.ge/features/effects | none | No |
| Two Dots (ID 50; replaced "Police") | WLED | Two coloured areas sweep across the strip. The old red/blue "Police" effect is retired in its favour | https://kno.wled.ge/features/effects | none | No |
| Rolling Balls | WLED | Balls roll along the strip and optionally collide, with trails | https://kno.wled.ge/features/effects | none | No (we have Bouncing Balls) |
| PS Hourglass (ID 207) | WLED particle system | Sand grains fall and pile up as in an hourglass, then the glass flips | https://kno.wled.ge/features/effects | none | No |
| PS 1D Balance (ID 209) | WLED particle system | Particles slosh back and forth as if the strip were being tilted | https://kno.wled.ge/features/effects | none | No |
| Heartbeat (ID 100) | WLED | The whole strip pulses in a "lub-dub" double beat | https://kno.wled.ge/features/effects | none | **Yes** (`heartbeat`) |
| Jack-o-Lantern / Akemi | WLED (2-D matrix only) | A pumpkin face whose mouth chomps; Akemi is the WLED mascot dancing | https://kno.wled.ge/features/effects | none | n/a (2-D only) |
| Cylon / The new KITT | Tweaking4All | A red eye bounces end to end. "New KITT" adds centre-out, out-to-centre and left/right scan variants | https://www.tweaking4all.com/hardware/arduino/adruino-led-strip-effects/ | https://www.tweaking4all.com/wp-content/uploads/2015/11/LEDEffect-NewKITT.mp4 | Partly (Larson yes; the KITT variants no) |
| Bouncing Balls / Meteor Rain | Tweaking4All | Balls with gravity; a meteor with a randomly decaying trail | same page | https://www.tweaking4all.com/wp-content/uploads/2015/11/LEDEffect-BouncingBalls.mp4 | **Yes** |
| TWANG | Critters (Arduino); bdring/TWANG32 (ESP32) | 1-D dungeon crawler. The player is a dot that moves and "twangs" to attack. There are enemies, lava, conveyors and a boss | https://github.com/Critters/TWANG · https://github.com/bdring/TWANG32 · https://hackaday.com/2018/01/24/diy-dungeon-crawler-game-plays-on-single-led-strip | https://www.youtube.com/watch?v=9yf_VINmbTE · ESP32 build: https://www.youtube.com/watch?v=_6ZrDjNiuQI | No (game) |
| Line Wobbler | Robin Baumgarten | The original 1-D dungeon crawler on a 5 m strip, controlled with a doorstop spring | https://wobblylabs.format.com | https://www.youtube.com/watch?v=RwTzxkWDwq8 · https://www.youtube.com/watch?v=1j8YAAcBU8Y | No (game) |
| 1D Pong | mircemk (Hackaday 2021); ogermer/1d-pong (ESP32, has an attract mode); Jason Hotchkiss | A ball travels between the two ends and players "hit" it with buttons; the score shows in the middle | https://hackaday.com/2021/01/26/linear-pong-loses-a-dimension-but-remains-challenging · https://github.com/ogermer/1d-pong · https://hackaday.com/2012/08/22/one-dimensional-pong-is-a-great-use-for-led-strips | https://www.youtube.com/watch?v=29hqfJcfWro · https://www.youtube.com/watch?v=w5ExMHo6OrI | No |
| 1D RGB Invaders | WorksAsDesigned (ESP32) | A line of coloured invaders creeps toward the player, who fires matching colours to clear them | https://www.hackster.io/news/one-dimensional-space-invaders-looks-surprisingly-fun-a2f1711c9ab7 (unverified, 403) | https://www.youtube.com/watch?v=O40pAH3lUvM | No |
| Cyclone | TECHOOL Lab (Arduino arcade) | A light runs around a ring; press to stop it exactly on the target LED | — | https://www.youtube.com/watch?v=r9PzCeS--BA | No |
| ARCA1D (Stacker, Pong) | hackaday.io | A 1-D arcade: "Stacker" stacks moving blocks; Frogger and a Chrome Dino game are only planned | https://hackaday.io/project/197707-arca1d | none | No |
| S-O-U-P "Save Your Planet" | Elektor Labs | A 1-D strip shooter game | https://www.elektormagazine.com/labs/1d-led-strip-game-s-o-u-p-save-your-planet | none | No |

**Searched, found nothing ready-made** (web searches on 2026-11-24): a 1-D cuckoo clock, bowling, cat chasing a mouse, an inchworm, a 1-D snake (only 2-D matrix versions exist), a dedicated firefly effect (only generic twinkles), a sleeping or breathing face, a running man. Twinkly and Govee permanent lights have no documented "eyes" scene; checked on the Govee product and blog pages only. xLights' "Faces" effect needs a model that has mouth and eye nodes, so it does not apply to a plain strip.

---

## 2. Proposed new effects (our designs)

These conventions hold for every proposal:
- **Speed** scales motion.
- **Intensity** (our single "@" slider) sets the number of actors or how often events happen.
- **Palette** colours the characters.
- **Background** is black unless stated.
- **Timing** uses `millis()`, so the look does not depend on the frame rate.
- **Positions** are fixed-point (Q8) with anti-aliasing, so slow motion stays smooth on short strips.
- **Size** is given in LEDs and grows with strip length (`n / 144`), so the look holds at 50 and 600 LEDs.
- **Complexity:** S = ≤ 1 day and ≤ 32 B of state; M = 1–3 days; L = more than 3 days or needs a sprite/state table.

### 2.1 Curious Eyes (S-M): the eyes you asked for

- **Shows:** 1–4 pairs of cartoon eyes. Each eye is a white or pale sclera 3–7 LEDs wide, with a 1–2 LED pupil in the palette colour. The two eyes of a pair sit 2–4 LEDs apart.
- **Animates:** each pair runs a small random "mood" state machine:
  - **look left / right:** the pupil slides inside the sclera;
  - **blink:** the sclera closes from both edges to a 1-LED line, then reopens, in 150 ms;
  - **wink:** one eye only;
  - **squint:** narrower and dimmer;
  - **surprise:** the eye widens to 7 LEDs and the pupil shrinks;
  - **roll eyes:** the pupil sweeps fully left to right;
  - **cross-eyed:** both pupils move inward.

  Pairs drift slowly along the strip. Two neighbouring pairs sometimes "look at each other".
- **Intensity:** the number of pairs, and how often moods change.
- **Palette:** the iris colour. Sclera = colour 2 (default warm white).
- **On 144 LEDs:** 2 pairs, each about 14 LEDs wide. Even at 5 LEDs per eye, the pupil moving inside the eye reads clearly from 3 m.

### 2.2 Shy Eyes & Firefly (M)

- **Shows:** one pair of eyes (as in 2.1) and a yellow-green firefly. The firefly is a dot that blinks with a soft glow.
- **Animates:** the firefly wanders on a smooth noise path. The pupils follow it. When it comes within 6 LEDs, the eyes go wide, blink twice and close. The firefly then darts away, and the eyes reopen slowly.
- **Intensity:** the number of fireflies (1–3).
- **Palette:** the firefly colour.
- **On 144 LEDs:** the eyes sit near the middle and the firefly crosses the whole strip in about 6 s.

### 2.3 Cat & Mouse (S-M)

- **Shows:** a grey mouse (2 LEDs) and an orange cat (4-LED body plus a dimmer 2-LED tail).
- **Animates:** the cat accelerates after the mouse. The mouse dives into a "hole", a dark 3-LED gap with a dim rim. The cat overshoots, "skids" (a brief white flash under it), turns and creeps back. Now and then the roles swap: the mouse chases the cat, which turns pale and runs.
- **Intensity:** how often the chase restarts, and how many mice (1–3).
- **Palette:** the cat colour. Colour 2 is the mouse.
- **On 144 LEDs:** one chase lasts about 4 s, then there is a pause.

### 2.4 Inchworm (S)

- **Shows:** a green worm of 6–10 LEDs: a bright head, a body with stripes, and a dim tail.
- **Animates:** the worm moves in real inchworm style:
  1. The tail pulls up to the head; the body bunches into a brighter "hump" of 3 LEDs.
  2. The head stretches forward.
  3. Repeat.

  It eats red "leaf" dots and grows 1 LED per leaf. At the end of the strip it pauses, the head "looks" (a small flicker), and it turns around.
- **Intensity:** the number of worms and leaves.
- **Palette:** the body gradient.
- **On 144 LEDs:** 2 worms crossing in about 20 s. This is the calmest of the funny effects, and fine for every day.

### 2.5 Sleepy Face (S-M)

- **Shows:** closed eyes, drawn as two 4-LED dim lines, over a strip that "breathes" slowly (6 s cycle).
- **Animates:** small "Z" puffs leave the face on each exhale, drift away growing and fading, and are gone in 2 s. Every 20–40 s one eye opens halfway, the pupil glances left and right, and the eye closes again. Rarely, a "snore": a fast double pulse.
- **Intensity:** how often it peeks.
- **Palette:** the breathing glow (default: deep blue).
- **On 144 LEDs:** the face at about LED 60, with the Zs drifting toward the far end. A good bedtime or night mode.

### 2.6 Bowling (M)

- **Shows:** 10 white "pins" packed in the last 12 LEDs. A ball (3 LEDs, palette colour) rolls from LED 0.
- **Animates:** the ball accelerates and wobbles slightly. On impact the pins fly apart as particles: some bounce off the end, some roll back. A "STRIKE" means all pins fall: the strip flashes 3 times. A "split" leaves 2 pins standing; the ball comes back for the spare. The pins then "reset" by dropping back in one at a time.
- **Intensity:** strike probability.
- **Palette:** the ball colour.
- **On 144 LEDs:** one frame of bowling takes about 5 s. The particles reuse our Starburst/Popcorn physics.

### 2.7 Cuckoo Clock (M)

- **Shows:** a pendulum (a 2-LED dot ticking left and right near LED 0), a "door" in the middle, and a yellow bird.
- **Animates:**
  1. Every 20–60 s (intensity) the door's two halves slide apart.
  2. The bird pops out 3 LEDs and back, K times, with a white "chirp" flash each time. K is the current hour mod 12, or random.
  3. The door closes.

  Between cuckoos, the pendulum ticks gently.
- **Palette:** the case colour (wood tones by default).
- **On 144 LEDs:** the door spans LEDs 66–78 and the bird pops out to LED 81. Funny with a real clock: our firmware already has time-of-day for the scheduler.

### 2.8 Ghost Hunt (M)

- **Shows:** 2–4 pale ghosts (5 LEDs, with soft edges that wobble in brightness). A flashlight beam is a bright warm cone, 8 LEDs, sweeping from one end.
- **Animates:** the ghosts drift and bob, using a sine on brightness. When the beam reaches a ghost, it flashes white and rushes away, or "vanishes" (fades fast) and reappears elsewhere. When the beam goes off, all the ghosts creep in closer.
- **Intensity:** the number of ghosts.
- **Palette:** the ghost tints (pale green, purple and blue by default).
- **On 144 LEDs:** 3 ghosts. A seasonal partner to Halloween Eyes.

### 2.9 Snake (S-M)

- **Shows:** a snake (head plus a body with a palette gradient) and a red apple dot.
- **Animates:**
  1. The head moves toward the apple. It reverses at the ends; on a ring it wraps around.
  2. Each apple eaten adds 2 LEDs and gives a brief brighten along the body.
  3. When the head would hit its own tail, it is "game over": the snake blinks 3 times and crumbles into falling pixels. A new 3-LED snake starts.
- **Intensity:** the starting speed. The snake speeds up as it grows.
- **Palette:** the body.
- **On 144 LEDs:** a game lasts about 1–2 min.

### 2.10 Squishy Ball (S)

- **Shows:** one or more balls that squash and stretch, which reads as more lively than our Bouncing Balls.
- **Animates:** the ball falls toward LED 0, the "floor". While it falls fast, it stretches to 4 LEDs and dims at the tail. On impact it squashes to a wide, flat, brighter 6 LEDs for 80 ms, then springs up. Sometimes it "bounces wrong" and wobbles at the top. With 2+ balls, they bounce off each other and both squash.
- **Intensity:** the number of balls.
- **Palette:** the ball colours.
- **On 144 LEDs:** one ball falls the whole strip in about 1.2 s. Costs very little: one float per ball, as in Bouncing Balls.

### 2.11 Police Chase (S)

- **Shows:** a getaway car (2 white "headlight" LEDs at the front, 1 red tail LED) and a police car whose light bar strobes red and blue.
- **Animates:** the police car gains on the getaway car. The getaway car brakes, its tail light flares, and it reverses past. Both cars turn around at the ends. Sometimes a second police car joins in from the other end. The strobe lights up the "road" next to the police car: neighbouring LEDs flash at low level.
- **Intensity:** the number of police cars (1–3).
- **Palette:** the getaway car colour.
- **On 144 LEDs:** fast and loud. A party mode, not for Christmas.

### 2.12 Stadium Wave with a Latecomer (S)

- **Shows:** the strip is a crowd: each LED is a dim "seated" fan in palette colours.
- **Animates:** a "Mexican wave" (a bright 10-LED crest) runs end to end, and each fan "stands up" (brightens) as it passes. One random fan is late: it stands up alone after the wave has gone, looks around (flickers), and sits down. Sometimes two waves meet in the middle and the crowd cheers: random sparkle for 1 s.
- **Intensity:** how often waves come, and how many latecomers there are.
- **Palette:** the crowd colours (team colours: our 2- and 3-colour palettes work well).
- **On 144 LEDs:** one wave crosses in about 2 s. Nearly free to compute.

### Build order

**Curious Eyes first.** It is the request, and nothing else on the web does it. Then come Inchworm, Squishy Ball, Stadium Wave and Police Chase: all S, and shared helpers cover them. After that, Cat & Mouse, Snake and Sleepy Face; Bowling, Cuckoo, Ghost Hunt and Shy Eyes last.

**Shared helpers to write once:**
- an anti-aliased sprite blit (position Q8 plus a colour run);
- an "eye" renderer, used by effects 2.1, 2.2 and 2.5;
- a small particle pool, reused from our Starburst code.

**Licence:** treat ICU, PacMan, Tetrix and Ants as ideas only. Write our own code rather than copying theirs. Our earlier survey (`docs/research/30_effects_survey.md`) applied the same rule to Tweaking4All, which states no licence.
