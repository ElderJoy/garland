# Garland firmware — design options (2026-11-23)

## Summary

**Goal:** a standalone ESP8266 garland firmware with one purpose: a clean, garland-only web UI to pick animations and palettes, set speed and brightness, simple first Wi-Fi setup, and easy control of several garlands. The ESPurna MQTT command, queue and sequence layer is dropped.

**Recommendation in one line:** a new standalone repo, Arduino-ESP8266 C++ on PlatformIO. Port the existing animations nearly as-is. Drive the LEDs through the hardware UART1 on GPIO2 instead of bit-banging. Every garland's page lists and controls all garlands on the network. The LED count is found by a 20-second guided step in the UI, because WS2812 strips cannot report their length.

**Decided 2026-11-24 (Dmitry):** D1 → A (own Arduino-ESP8266 C++), D2 → A (new repo), D3 → B now (all garlands on every page + `garland.local`), C (synced animations) later, D4 → A (guided LED count in UI). OTA is nice-to-have, not a primary target.

---

## 1. What the current ESPurna garland gives us, and what hurts

| Keep | Drop / fix |
|---|---|
| 18 animations, 14 palettes, 1 s cross-fade between scenes (`code/espurna/garland/`) | ESPurna core: relays, sensors, MQTT, generic settings UI — 663 KB of firmware, which is too big for Wi-Fi (OTA) updates on a 1 MB ESP-01S |
| Gamma table, palette interpolation, frame budget model (`Scene::run`) | Adafruit NeoPixel bit-banging: interrupts off for ~30 µs per LED, so the soft watchdog has to be turned off for strips over 100 LEDs (`garland.cpp:563`) |
| | LED count fixed when the firmware is built (`GARLAND_LEDS` template parameter) |
| | `byte` sequence buffer breaks animations on strips over 256 LEDs (`anim_assemble.h:47`) |
| | MQTT command / queue / sequence layer (not needed) |

## 2. Platform and language (D1)

### Evidence
- **Rust on ESP8266 is dead.** `esp8266-hal` was archived on 2024-02-06. Espressif's Rust book says ESP8266 is not supported by `esp-hal`, and there is no Wi-Fi support for it in esp-rs. Espressif names the ESP32-C3 (ESP8685) as the pin-compatible replacement chip. Certain — sources below.
- **Rust is viable only on new hardware.** On an ESP32-C3, `esp-hal` + `embassy` + `esp-wifi` work, and the RMT peripheral drives WS2812 in hardware. That means a new controller board and rewriting every animation.
- **WLED** already runs on ESP-01S. Its `esp01_1m_full` build exists, but with `-D WLED_DISABLE_OTA` (WLED `platformio.ini`, main branch). It has a polished UI, an AP setup page, a "Nodes" list of other WLED devices and UDP sync groups. Each device's Nodes list is local to that device.
- **Arduino-ESP8266 C++:** the current animations are already this dialect, so porting is mostly mechanical.

### Options
| | Option | Gains | Costs |
|---|---|---|---|
| **A** | Own lean firmware, Arduino-ESP8266 C++ (PlatformIO) | Keeps the ESP-01S boards. Animations port nearly unchanged. A UI built only for the garland. Estimated 350–420 KB, so OTA likely fits on 1 MB (estimate, not built) | We write the web UI, Wi-Fi setup and discovery ourselves (~1–2 weeks of evenings) |
| **B** | WLED, with your animations added as custom effects | UI, Wi-Fi setup, apps, sync and Home Assistant work on day one | WLED's UI is a general-purpose LED console (100+ effects, segments), not garland-only. No OTA on 1 MB. Each animation is rewritten into WLED's per-frame effect API. We maintain a fork |
| **C** | Rust on ESP32-C3 | Modern toolchain, async, hardware LED driver, more RAM and flash | New hardware for every garland. Full rewrite of animations and UI backend. Slowest path |

**Pick: A.**

## 3. Where the project lives (D2)

- ESPurna is GPL-3.0 (`LICENSE`). The garland code is yours, but upstream has since edited it (Maxim Prokhorov, Hamed Ta). Simplest: the new project is GPL-3.0 too, crediting the origin.
- From ESPurna the new firmware needs only `code/espurna/garland/*` plus `Scene` and `Anim` from `garland.cpp` — no core, no build scripts.
- Keeping it inside the ESPurna fork means every upstream merge drags the new tree along. The build would also share `platformio.ini` with 200+ unrelated targets.

**Pick: a new repo** (`~/dev/my/proj/garland`, GitHub `ElderJoy/garland`).

## 4. Several garlands on one network (D3)

| | Option | How it feels | Costs |
|---|---|---|---|
| **A** | **Every garland shows all garlands.** Each announces itself by mDNS (`_garland._tcp`) and a UDP broadcast every few seconds. Every garland's page shows a card per garland plus "All". The page talks to each garland directly (WebSocket, which needs no CORS) | Open any garland's address and you control all of them. Nothing to switch | Discovery code (~200 lines); each ESP tracks ≤ 16 peers |
| **B** | A + a fixed name: the garland with the lowest chip ID answers `garland.local`; others answer `garland-<id>.local` | One bookmark, `http://garland.local`, that always works while any garland is on | `.local` works on desktop, iOS and Android 12+ (Android's resolver gained mDNS in Nov 2021); Android over VPN fails. The IP still works as a fallback |
| **C** | A + **synced animations**: selected garlands share a clock and run the same animation in step | Several garlands in one room look like one | Clock sync over UDP (~±10 ms); a "Sync" toggle |

**Pick: A + B now, C later as an add-on** (the protocol leaves room for it).

## 5. LED count detection (D4)

### Evidence
- WS2812 is one-way: each LED takes its 24 bits and passes the rest on from DOUT. Nothing comes back to the controller. Certain — this is how the protocol works.
- The ESP-01S RGB board exposes only GPIO2 (`hardware.h:2757`). The ESP8266 ADC pin is not on the ESP-01S, so measuring current needs extra hardware.

| | Option | Accuracy | Costs |
|---|---|---|---|
| **A** | **Guided count in the UI**: the page lights the strip up to LED *N* (a red last LED); you press ◀ ▶ or drag until the red LED is the strip's end. A binary-search mode asks "is the end lit?" about 9 times for up to 500 LEDs | Exact, about 20 s, once per garland | None. LED count becomes a runtime setting |
| **B** | Loop-back wire: the last LED's DOUT goes back to the ESP RX pin (GPIO3). Firmware sends pixels and counts what returns | Fully automatic | A wire along the whole strip plus soldering on the ESP-01S. Impractical for a long garland |
| **C** | Current sensing (INA219 or a shunt into an ADC) | Rough (±5 LEDs) | Extra board; no ADC pin on the ESP-01S |

**Pick: A.** The LED buffer is sized for up to 600 LEDs; RAM cost is about 6.6 KB of ~80 KB.

## 6. Settled technical choices (no decision needed)

- **LED driver:** NeoPixelBus `NeoEsp8266Uart1Ws2812xMethod` on GPIO2. GPIO2 is UART1 TX, which is exactly the RGB board's SIG pin. The UART sends the frame from its buffer without turning interrupts off, so the watchdog stays on and Wi-Fi stays stable. Known trap: calling `WiFi.mode()` / `WiFi.begin()` right after the LED driver starts corrupts the first frames; Wi-Fi starts first.
- **Wi-Fi setup:** first boot (or no known network within 30 s) → access point `Garland-XXXX` + captive portal. The page shows a scanned network list, you pick one, enter the password, done. A long press is not available (no button), so resetting Wi-Fi = power-cycling 3 times quickly.
- **Web UI:** one hand-written page, vanilla JS + CSS, gzipped into flash (target ≤ 30 KB). Live control over WebSocket. Sections: power and brightness; a grid of animation cards (tick = included in rotation; tap = play now); palette chips drawn as gradients from the palette data; speed; "change every N s" or "fixed"; garland list (D3).
- **Adding an animation:** one header file + one registration line. The UI gets the list from `/api/info`, so the page never changes.
- **Storage:** LittleFS, one JSON settings file; written only when settings change (no per-minute writes).
- **Updates:** OTA from the web page if the binary fits (expected); otherwise over USB as today.
- **Fixed on the way:** `seq` becomes `uint16_t` (strips over 256 LEDs); palettes are owned by value, which removes the dangling-pointer bug in the current one-colour palette.

## 7. Sources
- Espressif Rust book, hardware overview: https://docs.espressif.com/projects/rust/book/introduction/hardware-overview.html
- esp8266-hal (archived): https://github.com/esp-rs/esp8266-hal
- WLED platformio.ini: https://raw.githubusercontent.com/wled/WLED/main/platformio.ini
- WLED UDP sync and nodes: https://kno.wled.ge/interfaces/udp-notifier/
- NeoPixelBus ESP8266 methods: https://github-wiki-see.page/m/Makuna/NeoPixelBus/wiki/ESP8266-NeoMethods
- Android DNS resolver (mDNS since 2021-11): https://source.android.com/docs/core/ota/modular-system/dns-resolver
