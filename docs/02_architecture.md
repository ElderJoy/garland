# Garland firmware — architecture (draft for review, 2026-11-24)

## Summary

**What this is:** the design of the new standalone garland firmware for the ESP-01S + RGB adapter board (ESP8266, 1 MB flash, LED data on GPIO2). Nothing is coded yet. This doc, the effect and palette list (§9, §10) and the web page mockup (`docs/03_ui_mockup.html`) are for your review.

**Shape in five lines:**
1. **Effects are plain functions** in a table: adding an effect = one `.cpp` file + one line in `effects.def`. The web page reads the list from the device, so the page never changes.
2. **Time-based rendering:** speed means the same on 30 or 600 LEDs and does not drop when Wi-Fi is busy (today it drops ~45 % at 600 LEDs).
3. **LEDs are driven by the hardware UART1** on GPIO2 (NeoPixelBus), not bit-banging: the watchdog stays on and Wi-Fi stays stable.
4. **Wi-Fi:** first boot opens `Garland-XXXX` with a captive portal (the phone pops up the setup page). Reset = power-cycle 3 times quickly.
5. **Every garland's page shows all garlands** (UDP beacon); one of them answers `http://garland.local`.

**Content of v1:** the 18 existing animations (all bugs from the audit fixed) + 30 new effects from WLED/FastLED/WS2812FX, 14 existing + 22 new palettes, user-made custom palettes, a global "glitter" overlay.

**Budget (estimate, medium):** firmware ~380–420 KB (OTA limit 481 KB, so OTA likely fits); RAM ~12 KB for 600 LEDs (today ~22 KB).

**Decisions for you:** D5 (intensity slider), D6 (live strip preview on the page), D7 (how many effects in v1) — §12. Each has a default.

---

## 1. Goals and non-goals

| Goal | How it is met |
|---|---|
| Clean, optimised garland on the current ESP-01S hardware | Integer math only in the frame loop; one UART-driven LED output; no heap allocation after boot (§4, §5) |
| Reproduce the current animations and palettes | Algorithms and constants kept; the 14 palettes and the brightness curve copied verbatim (§9, §10) |
| Easy to add effects and palettes | One file + one table line per effect; one table line per palette (§3) |
| Nice garland-only web page | Hand-written page, ~25 KB gzipped, served from flash (§7, mockup) |
| Simple Wi-Fi setup | Captive portal with a network list (§6) |
| Several garlands without switching addresses | UDP beacon + peer list + `garland.local` (§8) |
| Robust | Safe mode after boot loops, atomic settings writes, watchdog never disabled, host tests for every effect (§11) |

**Non-goals:** MQTT, commands/queues/sequences, Home Assistant, segments, 2D matrices, audio-reactive effects. OTA is nice-to-have, not a target. Synced animations across garlands (D3 option C) come later; the protocol leaves room for it (§8.4).

## 2. Project structure

```
garland/                         GPL-3.0, GitHub ElderJoy/garland
├─ platformio.ini                envs: esp01s (default), esp01s-async (600+ LEDs), native (host tests)
├─ src/
│  ├─ main.cpp                   setup()/loop(): boot order, cooperative scheduler, nothing else
│  ├─ config.h                   pins, MAX_LEDS, FPS, timings — all build constants in one place
│  ├─ led/      output.{h,cpp}   NeoPixelBus wrapper: brightness curve, power limit, show pacing
│  ├─ fx/       fx.h             Fx context + effect contract
│  │            math8.h          vendored lib8tion subset (MIT): scale8, qadd8, sin8, beatsin, random16, inoise8
│  │            effects.def      THE registry: one line per effect
│  │            effects/*.cpp    one file per effect (or per small family)
│  ├─ pal/      palettes.def     THE palette table: one line per palette, data in PROGMEM
│  │            palette.{h,cpp}  256-entry lookup table for the active palette
│  ├─ scene/    scene.{h,cpp}    playlist, rotation, crossfade, overlay, frame clock
│  ├─ net/      wifi.cpp         Wi-Fi state machine (ESPurna-style, ~300 lines)
│  │            portal.cpp       soft-AP, captive DNS, setup form
│  │            web.cpp          HTTP routes, gzipped UI, /api/*
│  │            ws.cpp           WebSocket control channel (port 81)
│  │            peers.cpp        UDP beacon, peer table, garland.local leader
│  └─ sys/      settings.cpp     /cfg.json, debounced atomic writes
│               boot.cpp         crash counter → safe mode; power-cycle counter → Wi-Fi reset
│               ota.cpp          optional /update (only if the image fits)
├─ web/                          Vite project: index.html, app.js, style.css
├─ tools/embed_ui.py             PlatformIO pre-build step: vite build → gzip → src/net/ui_gz.h
└─ test/                         native tests: every effect × LED counts 1, 2, 17, 255, 256, 600
```

Reference for layout, Wi-Fi, web and settings patterns: this ESPurna repo (`code/espurna/wifi.cpp`, `web.cpp`, `system.cpp`, `settings.cpp`), simplified about 10×.

**Pinned stack** (from research report 40): espressif8266@4.2.1 (core 3.1.2), LWIP2 low-memory, 160 MHz, flash map `eagle.flash.1m64.ld` (64 KB LittleFS), NeoPixelBus 2.8.4, links2004/WebSockets 2.7.2, ArduinoJson 7.4.3, core `ESP8266WebServer`, core `DNSServer`.

## 3. Effect contract and registry

### 3.1 The contract (one shape for ported and new effects)

```cpp
struct Fx {
  // read-only for the effect
  Rgb*      px;          // frame buffer, n pixels, cleared on first frame
  uint16_t  n;           // LED count (1..MAX_LEDS) — every index is uint16_t
  uint32_t  now;         // ms, scaled by speed (see 3.3)
  uint16_t  dt;          // scaled ms since the previous frame, capped at 100
  uint8_t   speed, intensity;   // 0..255
  const PaletteLut& pal; // pal.at(i8) → Rgb, pal.contrast(i8) for two-colour effects
  Rng&      rng;         // xorshift32, seeded once from the hardware RNG
  // state owned by the effect
  uint32_t  call;        // 0 on the first frame → initialise
  uint32_t  step; uint16_t aux0, aux1;  // free scratch
  template<class T> T* state(uint16_t count = 1);  // typed view of the effect arena, zeroed on call 0
  uint16_t  steps(uint16_t periodMs);   // fixed-timestep helper for ported effects (3.2)
};
using EffectFn = void (*)(Fx&);
```

- **No classes, no `new`, no virtuals.** State lives in one 4 KB arena (`fx.state<T>(count)`), zeroed when the effect starts. If an effect asks for more than fits (e.g. 4 B/LED × 1200 LEDs), it gets `nullptr` and must draw a solid palette fill instead; the host tests enforce that.
- **Bounds:** effects write only `px[0..n-1]`. The host test runs every effect with a guard zone after the buffer and fails on any write into it.

### 3.2 Two ways to move, one contract
- **New effects (WLED style)** compute the frame from `fx.now`: `pos = beatsin16(...)`, `bright = sin8(now >> 3)`. Speed never depends on frame rate.
- **Ported effects** keep their per-step integer algorithms verbatim. They call `for (uint16_t k = fx.steps(23); k; --k) stepOnce(fx);` — a fixed-timestep accumulator. 23 ms is today's step at 60 LEDs and speed 50, so the old look is reproduced, now exact on wall-clock time. At most 4 steps per frame, so a stall cannot spiral.

### 3.3 Speed
One global speed slider (0..255, default 128). The scene feeds the effect a scaled clock: `now += dt_real * speedFactor`, where `speedFactor` goes from 0.25× to 4× on an exponential curve (fixed-point Q8). Every effect gets correct speed control for free. An effect may also read `fx.speed` directly where "speed" means something else (e.g. Fire's cooling).

### 3.4 Registry — `src/fx/effects.def`

```cpp
//     id (stable, saved)  function        UI metadata (WLED format)                       default palette
EFFECT(start,              fxStart,        "Start@;!;;",                                    rainbow)
EFFECT(twinklefox,         fxTwinkleFox,   "TwinkleFox@,Density;!;;ix=180",                 retro_c9)
EFFECT(fire2012,           fxFire2012,     "Fire@Cooling,Spark rate;!;1;sx=64,ix=160",     heat)
```

- `effects.def` is included twice by an X-macro: once to build the `PROGMEM` table, once to declare the functions. Adding an effect = write `effects/fx_twinklefox.cpp` + add one line.
- **The id is a stable string** (`twinklefox`) and is what settings store. Reordering or adding effects never shifts a saved choice (today indices shift: `garland.cpp:317`).
- **Metadata string** (WLED format): name, then labels for the intensity slider (empty = slider hidden), flags (`1` = looks best on short strips, etc.), defaults. The page builds its controls from it. No per-effect UI code.

### 3.5 Global overlay
"Glitter" (random white sparks over any effect, from FastLED DemoReel100) is applied by the scene after the effect, with its own on/off and density. It works with every effect at once.

## 4. Scene, frame loop and memory

### 4.1 Frame loop (inside `loop()`)
```
every pass:  wifi.tick() · web.handle() · ws.loop() · peers.tick() · settings.tick()
when frame due (micros-based, 50 fps cap; re-anchor after a stall):
   scene.render()   → effect(fx) into the frame buffer
                    → crossfade with the snapshot buffer (8-bit blend, 1 s)
                    → glitter overlay
   output.show()    → palette/brightness curve → power limit → NeoPixelBus Show()
   skip Show() when the frame did not change (static effects, power off)
```
- Frame rate is capped at 50 fps (≤ 300 LEDs) or 40 fps (600 LEDs). The wire time is 30 µs per LED, so 600 LEDs = 18 ms per frame (certain — WS2812 arithmetic).
- No `wdtDisable()` anywhere (today: `garland.cpp:563`).
- Wi-Fi calls that mask UART interrupts (`WiFi.mode/begin/softAP`) are issued only right after a `Show()` finished, by the Wi-Fi state machine asking the scene for a "quiet slot". This avoids the corrupted-frame trap of the async driver (NeoPixelBus discussion #532).

### 4.2 Scene (what plays)
- **Playlist:** the effects and palettes you ticked on the page. Mode **Rotate** (every *N* s, or random 15–30 s as today) or **Fixed**. Never the same effect or palette twice in a row (today's rule, `garland.cpp:397-410`).
- Each effect can be marked **"own palette"** (e.g. Fire uses Heat, Pacifica uses its ocean palettes) — then the palette rotation skips it.
- **Crossfade** 1 s between scenes (today's value), integer blend `a + ((b − a)·w >> 8)`; today it uses 3 float multiplies per LED (`garland.cpp:533`).
- **Power:** on/off with a 0.5 s fade. Optional **auto-off timer** (1–12 h) — small, useful for a tree.

### 4.3 Memory (600 LEDs, estimate from struct sizes — medium)

| Buffer | Size | Note |
|---|---|---|
| Frame buffer | 1.8 KB | 3 B/LED |
| Crossfade snapshot | 1.8 KB | allocated once at boot, used only during fades |
| NeoPixelBus buffer | 1.8 KB (sync) / 3.6 KB (async) | |
| Effect arena | 4 KB | covers the biggest effect: Fairy Twinkle 4 B/LED = 2.4 KB at 600 |
| Palette LUTs | 1.5 KB | active + previous (for palette crossfade) |
| **Total LED side** | **~11–13 KB** | today ~22 KB (audit §5) |

Buffers are sized once at boot for `MAX_LEDS` (600 default, build constant), so changing the LED count never reallocates and the heap never fragments.

## 5. LED output

- **Driver:** NeoPixelBus `NeoEsp8266Uart1Ws2812xMethod` on GPIO2 (sync). The UART sends from its FIFO; interrupts stay on; `Serial` stays free for logs. It blocks ~18 ms per frame at 600 LEDs (~70 % of CPU at 40 fps) — fine up to ~300 LEDs.
- **Build env `esp01s-async`** switches to `NeoEsp8266AsyncUart1Ws2812xMethod`: near-zero CPU, but `Serial` is unusable (logs then go to the page), and frames must not overlap a Wi-Fi mode change (handled by the quiet slot, §4.1). Pick it if your strip is long and the page feels slow.
- **Colour order and chip** (GRB WS2812 by default) are build constants; RGB/BRG selectable in settings without rebuild (cheap swizzle in `output.show()`).
- **Brightness curve:** today's `bri_lvl` table (`scene.h:112-121`, 256 B, gamma ≈ 2.5) copied verbatim, kept in RAM for speed.
- **Power limit:** optional mA budget for your power supply. Each frame's current is estimated (≈ 20 mA per channel at full) and the frame is scaled down to fit. Default off; the page asks for the PSU size during LED setup.
- **Boot:** `Begin()` + all-off + `Show()` first thing in `setup()`, so GPIO2's boot toggling leaves no garbage on the strip.

## 6. Wi-Fi and first setup

### 6.1 State machine (simplified ESPurna, `wifi.cpp:2808-2979`)
`Boot → Scan → Connect → WaitEvent → Connected`, failure → `Fallback`.
- `WiFi.persistent(false)`, SDK auto-connect off; credentials live in our `/cfg.json`, so the SDK never rewrites its flash sectors.
- Events only (`onStationModeGotIP` / `onStationModeDisconnected` set flags); never trust `WiFi.status()` for link loss (ESPurna `wifi.cpp:1634-1655`).
- Up to 2 saved networks, scanned and sorted by signal, 3 tries × 3 s each.
- Lost link → retry after 9 s. No connection for 2 min → fallback AP + portal while STA keeps retrying every 120 s. STA retries **pause while a phone is connected to the AP**, so the setup phone is not kicked off (an ESPurna gap).
- Sleep off (`WIFI_NONE_SLEEP`) — steady WebSocket latency; the garland is mains-powered.

### 6.2 Captive portal
- AP `Garland-XXXX` (last 4 hex of chip id), open, 192.168.4.1. DNS answers every name with 192.168.4.1.
- Any request for another host → `302 http://192.168.4.1/`. This triggers the "Sign in to network" pop-up on Android, iOS, Windows and Firefox (probe list in report 40 §4).
- The setup page is a plain HTML form that works without JavaScript (the iOS pop-up browser is limited): network list from a scan with signal bars, password, garland name. Submit → the device tries the network while keeping the AP, then shows "Connected: http://garland.local · 192.168.1.23". The AP closes 60 s after success.

### 6.3 Reset without a button
Power on three times, each time for less than 5 s → Wi-Fi settings are wiped and the portal starts; the strip blinks amber three times to confirm. The counter lives in a tiny flash file, because RTC memory is lost on power-off (certain — report 40 §6).

## 7. Web server, API and page

### 7.1 Server
- Core `ESP8266WebServer` on port 80 + `WebSocketsServer` on port 81 (sync; maintained; a malformed request only closes a socket). The async server was rejected: its ESP8266 TCP layer is archived with an open heap-corruption bug (#511).
- The page is one gzipped file in flash (~25 KB target) with an `ETag` per firmware build, so a phone downloads it once per firmware version. The one-time download pauses the animation for ~0.1–0.3 s (medium — not measured).
- Unknown path → 404 and close (ESPurna `web.cpp:372-387`).

### 7.2 API
| Call | Purpose |
|---|---|
| `GET /` | the page |
| `GET /api/info` | firmware, chip id, name, MAX_LEDS; effect list (id, metadata); palette list (id, name, 16 preview colours, so the page draws gradient chips) |
| `GET /api/state` | current state (same JSON as the WebSocket state frame) |
| `GET /api/peers` | peer table incl. itself (§8) |
| `GET /api/scan`, `POST /api/wifi` | portal and settings |
| `POST /update` | firmware upload, only if built with OTA (§11.3) |
| `ws://<ip>:81/` | live control: client sends `{"on":1}`, `{"bri":120}`, `{"fx":"twinklefox"}`, `{"pal":"c9"}`, `{"spd":90}`, `{"ix":180}`, `{"list":{…}}`, `{"leds":312,"cal":1}`; device pushes the state on change, ≤ 20 frames/s, dropped (not queued) for slow clients; max 4 clients |

Cross-origin rules: the WebSocket accepts only private-network or `.local` origins (blocks hijacking from internet pages); `GET /api/*` answers `Access-Control-Allow-Origin: *` so garland A's page can read garland B's info.

### 7.3 Page (see `docs/03_ui_mockup.html`)
- **Top:** garland switcher chips — `All` · `Tree` · `Window` · `Porch` (each with online dot); power button; brightness slider.
- **Now playing:** effect name, palette gradient, rotation timer; optional live strip preview (D6).
- **Effects:** grid of cards grouped Twinkle · Fire · Movers · Waves · Festive. Tap = play now; checkbox = in rotation. Search box.
- **Palettes:** gradient chips grouped Christmas · Warm · Cold · Rainbow · Custom; tap = use now, check = in rotation; "+" opens the custom palette editor (1–16 colour stops).
- **Motion:** speed, intensity (label from the effect), glitter, rotate every N s / fixed.
- **Settings sheet:** name, LED count (guided, §7.4), colour order, PSU limit, Wi-Fi, firmware.
- Dark theme by default (evening use), light theme follows the phone. Works one-handed on a phone; no external fonts or CDNs (the portal has no internet).

### 7.4 Guided LED count (D4 → A)
The page shows a stepper with the last lit LED in red, everything before it dim white. **Coarse:** buttons −50 / −10 / −1 / +1 / +10 / +50 and a slider up to MAX_LEDS. **Fast path:** "find the end" binary search — 9–10 yes/no taps for up to 600 LEDs ("Is the red LED lit?"). Save → stored in settings, no reboot needed (buffers are sized for MAX_LEDS).

## 8. Several garlands

### 8.1 Discovery
Every 5 s (and at boot or IP change) each garland broadcasts a beacon to UDP port 4210:
`{"v":1,"id":"51a7bd","name":"Tree","ip":"192.168.1.23","ws":81,"leds":312,"fw":"1.0.0"}` (< 120 B).
Each garland keeps a static 16-entry peer table with a 20 s expiry. A manual "add garland by IP" field covers routers that block client-to-client broadcast.

### 8.2 One address
The garland with the lowest chip id among live peers answers `garland.local`; the others answer `garland-<id>.local`. Leadership moves automatically when that garland goes off (mDNS caches may need ~2 min). The IP always works too.

### 8.3 Page behaviour
The page fetches `/api/peers` from the garland it was loaded from, then opens one WebSocket per garland **by IP** (`.local` in browsers is unreliable on Android). `All` sends each command to every garland.

### 8.4 Later: synced animations (D3 → C)
Beacon field `"t"` (ms clock) + a "sync group" setting. Time-based effects then share `now` and look identical across garlands. No protocol change needed now.

## 9. Effects in v1

### 9.1 Ported — the 18 existing (bugs from the audit fixed)

| id | Name | Fixes on the way (audit §2) |
|---|---|---|
| start | Start | — |
| glow | Glow | dead `inc`; one-colour palette no longer blinks to black |
| pixiedust | Pixie Dust | contrast/random inconsistency; one-colour palette |
| sparkr | Sparkr | glow on `pos`; works above 256 LEDs |
| stars | Stars | works above 256 LEDs |
| spread | Spread | width cap and byte underflow; scratch buffer cleared |
| randcyc | Random Cycle | PRNG instead of `micros()` per LED |
| fly | Fly | works above 256 LEDs |
| comets | Comets | no heap per respawn |
| assemble | Assemble | phase reset; works above 256 LEDs |
| dolphins | Dolphins | LED 0 now lit; no heap |
| salut | Salut | works on ≤ 15 LEDs; no 1 KB heap per shot |
| fountain | Fountain | out-of-bounds write on ≤ 18 LEDs |
| randrun | Random Run | fixed-point position instead of float |
| longwaves | Long Waves | unique name; head wraps (today UB after ~14 min) |
| shortwaves | Short Waves | same |
| wavecomets | Wave Comets | same |
| crosswaves | Cross Waves | no float blend per LED |

### 9.2 New — first batch (15, highest value for a Christmas garland)
TwinkleFox ★, Fairy Twinkle ★, Candle ★, Tri-colour Chase, Railway, Colorwaves, Pride, Meteor, Sinelon, Juggle, Ripple, Fire 2012, Popcorn, Bouncing Balls, Pacifica. Plus the global **Glitter** overlay.

### 9.3 New — second batch (15)
Twinkleup, Twinklecat, Snow Sparkle, Fairy, Noise, Plasma, Lake, Aurora, Starburst, Fireworks, Drip, Heartbeat, Larson Scanner, Dancing Shadows, Halloween Eyes.

Sources: WLED v0.14.4 (MIT), FastLED examples (MIT), WS2812FX (MIT); algorithms, constants and links per effect in research report 30 §3. Effects WLED already duplicates with ours were left out (Dissolve, Breathe, Colortwinkles, Running Lights, Multi Comet — report 30 §3.6).

**Total v1: 48 effects** (D7 decides whether batch 2 ships in v1).

## 10. Palettes in v1

34 palettes, chosen and recoloured with Dmitry on 2026-11-27 and 2026-11-30 in `docs/08_palette_preview.html` (generator `tools/palette_preview.py`). Sources: ESPurna garland, FastLED (MIT), WLED v0.14.4 (MIT); per-palette origin in that page.

| Group | Palettes |
|---|---|
| Christmas | Red Green White, Candy Cane, C9, Jul, Candy, Gold (id `fairy`) |
| Warm | Fire, Heat 2, Heat, Yelblu Hot, Sunset, Sun, Autumn |
| Cold | Ice, Blue, Icefire, Breeze, Fairy Reaf, April Night; Pacifica's 3 ocean palettes are internal to that effect |
| Green | Greens, Lime |
| Colourful | RGB, Rainbow, Rainbow Stripe, Temperature, Party, Magenta, Rewhi, Red Reaf, Toxy Reaf, Carousel (Dmitry's own), Summer, Pastel, Gaang |
| Custom | up to 4 user palettes from the page (1–16 colours each), plus "Single colour" |

**Format:** one line per palette in `palettes.def`; data in `PROGMEM` either as a colour list (the existing 14, cyclic linear blend, exactly as today `palette.h:25-32`) or as WLED gradient stops `{index,r,g,b}`. The active palette is expanded once into a 256-entry RAM table (768 B), so each LED costs one array read (today: a lazy cache per palette, ~11.5 KB when all are touched).

**Gamma (likely, check on hardware):** our brightness curve is applied at output. WLED v0.14.4 gradient data is already gamma-darkened, so it would come out too dark twice. Those palettes are marked `pregamma` and linearised when the table is built. I'll compare them side by side on your strip.

## 11. Robustness

### 11.1 Safe mode
Crash resets (exception / watchdog) counted in RTC memory; 3 crashes each within 60 s of boot → safe mode: LEDs off, effects off, AP + Wi-Fi, page with "safe mode" banner and firmware upload only. Same rule as ESPurna `system.cpp:1047-1084`, but counting crashes only.

### 11.2 Settings
`/cfg.json` on LittleFS: name, Wi-Fi (2 networks), LED count, colour order, PSU limit, brightness, speed, intensity, playlist, rotation, custom palettes, peers by IP. Live slider moves stay in RAM; the file is written 3 s after the last change, only if it differs, via `/cfg.tmp` + rename (atomic). Today brightness is written on every slider move (`garland.cpp:247`). A corrupt file → defaults, the bad file kept as `/cfg.bad`.

### 11.3 Updates
USB is the main path (your CH340 adapter, GPIO0→GND re-plug). OTA via `/update` if the final image is < 481 KB; the image header is checked before writing (ESPurna `ota.cpp:48-71`).

### 11.4 Heap and timing rules
No `String` in the frame loop or long-lived objects; constant strings in flash; no `JsonDocument` kept alive; `/api/status` reports free heap and largest free block. Every `loop()` pass < 50 ms.

### 11.5 Tests
`pio test -e native` builds the effect code on the PC with a tiny Arduino shim and renders 2,000 frames of every effect × palette at LED counts 1, 2, 17, 255, 256, 600, checking: no write outside the buffer, no arena overflow, deterministic with a fixed seed, not stuck black. This catches the whole class of bugs the audit found (out-of-bounds, byte overflow, nothing lit).

## 12. Decisions for you

### ⬛ D5 — A second slider for "how much" next to speed

**What's going on:** you asked for speed and brightness. Most new effects also have one "amount" knob (twinkle density, number of balls, fire spark rate). Without it, each effect is stuck at one look.

| | Option | What happens if you pick it | What it costs |
|---|---|---|---|
| **A** | Add an "intensity" slider whose label changes per effect ("Density", "Balls", "Sparks"); hidden when an effect has none | Each effect is tunable; WLED effects port 1:1 | One more slider on the page |
| **B** | Only speed + brightness; intensity fixed per effect | Simplest page | Many effects lose their best looks |

**My pick: A** — it is the knob that makes TwinkleFox and Fire look right on different strips · likely (WLED metadata in report 30 §2.1) · would change if you want a minimal page. *Silence = A.*

### ⬛ D6 — A live picture of the garland on the page

**What's going on:** the page can show a thin strip that mirrors what the garland shows right now (down-sampled to ~60 pixels, 10 frames/s). It helps when the garland is out of sight and when choosing effects.

| | Option | What happens if you pick it | What it costs |
|---|---|---|---|
| **A** | Live strip, on while the page is open and visible | You see the effect before walking to the tree | ~2 KB/s Wi-Fi per open page; ~1 ms CPU per frame sent |
| **B** | No live strip; static icon per effect | Less traffic | You must look at the garland |

**My pick: A** — the cost is small and it makes the effect grid usable from the sofa · medium (cost estimated, not measured) · would change if the 600-LED build shows frame drops. *Silence = A.*

### ⬛ D7 — How many new effects ship in the first version

**What's going on:** 30 new effects are listed (§9.2, §9.3). Each takes roughly 0.5–1.5 KB of flash and an hour of porting plus testing on the strip.

| | Option | What happens if you pick it | What it costs |
|---|---|---|---|
| **A** | Both batches (48 effects total), batch 1 first, batch 2 after the page works | Rich v1 | ~2–3 more evenings before v1; ~+20 KB flash |
| **B** | Batch 1 only (33 effects), batch 2 later | Faster v1 | Fewer effects at first |

**My pick: A** — you asked for "many other animations", flash has room (~60 KB left under the OTA limit, estimate) · medium · would change if the image exceeds 481 KB, then batch 2 moves to B automatically. *Silence = A.*

## 13. Implementation plan (after your review)

1. **Skeleton:** repo, `platformio.ini`, boot order, LED output, one static effect, serial log. Flash and check the strip lights. — proves the UART driver on your hardware.
2. **Effect engine + host tests:** `Fx`, arena, math8, palettes, scene, crossfade; port the 18 existing effects; all native tests green.
3. **Wi-Fi + portal + settings + power-cycle reset.** Flash, set up from your phone.
4. **Web page + WebSocket + guided LED count.**
5. **New effects batch 1, palettes.** Tune on the strip.
6. **Peers + garland.local.** Needs a second ESP to test (you have one?).
7. **Batch 2, OTA if it fits, README.**

Each step ends with a build, a flash and a check on your garland.

## 14. Sources
Research reports (full evidence): `docs/research/10_current_impl_audit.md`, `20_espurna_reference.md`, `30_effects_survey.md`, `40_esp8266_best_practices.md`. Design options and decisions D1–D4: `docs/01_design_options.md`.
