# Garland — sound reactive ideas (research, 2026-11-24)

## Summary

**The ESP-01S cannot hear music in any useful way.** It has no ADC pin, and its I2S microphone input pins (GPIO12/13/14) are not on the header. Its one cheap hack, a KY-038 comparator module on GPIO3, only gives a loud/quiet on-off signal.

**Ranked paths:**
1. **No new hardware (1–2 evenings, $0):** add a WLED "Audio Sync" receiver to our firmware. A PC app (WledSRServer on Windows, feed_my_wled on Linux/Mac) or a Python script sends volume, beat and 16 bands over Wi-Fi.
2. **Recommended — separate "ear" box (~$5, 4 wires):** ESP32-C3 SuperMini + INMP441 mic running stock WLED 16.0.1 as the Audio Sync sender. Same receiver as path 1. The garland stays as is, and one ear serves every garland.
3. **Mic inside the garland (~$5 + firmware port, 3–5 evenings):** replace the ESP-01S with an ESP32-C3 SuperMini + INMP441.

The phone mic via `http://papa.local` is blocked by Chrome. It works only behind a per-phone flag.

---

## 1. Options table

| Option | What it gives (level / beat / bands) | Hardware change | Effort | Cost | Evidence link |
|---|---|---|---|---|---|
| A. Analog mic (MAX9814/MAX4466) on ESP-01S TOUT | Level + slow beat, only through an envelope detector. No bands | Solder a wire to pin 6 of the bare QFN chip, plus a divider (TOUT is 0–1 V) and a diode-RC envelope circuit | Hard, fragile | ~$2 | https://forum.arduino.cc/t/is-it-possible-to-have-analog-input-on-esp-01/630310 |
| B. KY-038 / LM393 comparator DO → GPIO3 (RX) | Beat/peak only (one bit, threshold set by a trim pot). No level, no bands | 3 wires: VCC 3.3 V, GND, DO → GPIO3 | Easy, poor result | ~$1 | https://forum.arduino.cc/t/ky-037-ky-038-or-max9814/1313037 |
| C. I2S mic (INMP441) on ESP-01S | Nothing: impossible | Needs GPIO12/13/14, not on the ESP-01S header | — | — | https://github.com/esp8266/Arduino/blob/master/cores/esp8266/core_esp8266_i2s.cpp |
| D. PDM mic bit-banged via UART/GPIO on ESP-01S | Nothing practical | PDM needs a 1–3 MHz clock and synchronous sampling; UART RX is asynchronous | Research project | — | (reasoning, §2.4) |
| E. Wemos D1 mini (ESP-12F) + INMP441 on I2S | Level + beat + 8–16 bands, with our own integer FFT (WLED does not support this) | Replace the board, 5 wires | Medium–high (write FFT and AGC ourselves) | ~$4–5 | https://github.com/bertrik/espmicserver |
| F. ESP32-C3 SuperMini + INMP441 as the garland controller | Level + beat + 16 bands (WLED-grade code to port) | Replace the board, 4 mic wires + LED data | Medium (port firmware, 3–5 evenings) | ~$4–6 | https://kno.wled.ge/advanced/audio-reactive/ |
| G. ESP32 / ESP32-S3 + INMP441 | Same as F, more CPU headroom; classic ESP32 also takes analog mics | Bigger board | Same as F | ~$5–8 | https://kno.wled.ge/advanced/audio-reactive/ |
| H. Audio Sync receiver in our firmware + separate "ear" (ESP32-C3 + INMP441, stock WLED) | Level + beat + 16 bands + dominant frequency | None on the garland. Ear box: 4 wires | Low (receiver ~150 lines + effects) | ~$5 for the ear | https://mm.kno.wled.ge/soundreactive/sync |
| I. Audio Sync receiver + PC app/script | Same as H. Reacts to what the PC plays (loopback), or to a PC mic | None | Low | $0 | https://github.com/Victoare/SR-WLED-audio-server-win |
| J. Phone mic in the garland web page | Level + beat + bands (Web Audio FFT in the phone) | None | Low code, but the browser blocks it on plain http | $0 | https://developer.mozilla.org/en-US/docs/Web/API/MediaDevices/getUserMedia |

---

## 2. ESP-01S as is

### 2.1 Analog mic needs the ADC (TOUT) — not reachable without micro-soldering
- **TOUT is not routed to the ESP-01/01S header** (certain — forum thread above: users solder to chip pin 6; one of two attempts failed).
- The bare-chip ADC range is **0–1 V**, 10-bit. A MAX9814 outputs about 2 Vpp on a 1.25 V bias, so it needs a divider.
- **The real blocker is the sample rate.** The Arduino-ESP8266 reference says: "Calling `analogRead()` too frequently causes WiFi to stop working. When WiFi is under operation, `analogRead()` result may be cached for at least 5ms" (certain — https://arduino-esp8266.readthedocs.io/en/latest/reference.html section "Analog input"). 5 ms = at most ~200 readings per second, far too slow for audio (needs ≥ 8 000/s). Only an analog envelope (diode + RC low-pass after the mic amp) could be read at that rate: volume and slow beats, no bands.
- **Verdict:** high effort, fragile, poor result. Not recommended. The same 5 ms limit applies to A0 on a D1 mini, so an analog mic is no better on any ESP8266.

### 2.2 KY-038 / LM393 sound sensor on a digital pin
- The module is a capsule mic + LM393 comparator. DO switches when the sound crosses a trim-pot threshold. Forum users report it has no amplifier stage and a short range (certain — https://forum.arduino.cc/t/ky-037-ky-038-or-max9814/1313037).
- **What it gives:** a one-bit "loud now" pulse. Effects can flash on peaks; there is no volume and no spectrum. The threshold drifts with room loudness, so it needs manual tuning.
- **Pin choice:**
  - **GPIO0 — avoid.** It must be HIGH at boot, otherwise the ESP enters the UART bootloader (certain — https://arduino-esp8266.readthedocs.io/en/latest/boards.html "Boot Messages and Modes"). A comparator that pulls DO low during power-up would stop the garland from booting.
  - **GPIO3 (RX) — usable.** After boot it is a normal input, and we lose only serial receive. The sensor must be unplugged while flashing over serial, because its pull-up fights the programmer's TX. OTA updates avoid this.
- **Power:** feed the module from **3.3 V**, not 5 V. Its DO pull-up then stays at 3.3 V logic (the ESP8266 is a 3.3 V part).
- **Verdict:** feasible in 30 minutes, but "blinks on claps" quality. Fine only as a toy.

### 2.3 I2S digital mic (INMP441, SPH0645) — needs GPIO12/13/14
- The ESP8266 I2S receiver has fixed pins: `I2SI_DATA 12`, `I2SI_BCK 13`, `I2SI_WS 14` (certain — `core_esp8266_i2s.cpp` lines 84–86 in the Arduino core).
- A working ESP8266 + INMP441 project uses exactly these pins on a D1 mini: D6 = GPIO12 = SD, D7 = GPIO13 = SCK, D5 = GPIO14 = WS (certain — https://github.com/bertrik/espmicserver README).
- The ESP-01S header has only GPIO0/1/2/3, so **I2S input is impossible on the ESP-01S**.

### 2.4 PDM / bit-banged tricks
- A PDM mic needs a 1–3 MHz clock out and the data bit sampled on each clock edge. On the ESP-01S that means GPIO bit-banging at MHz rates (impossible with Wi-Fi running), or UART TX as a clock with UART RX as the sampler. UART RX resynchronises on start bits, so it cannot sample a continuous bitstream (likely — reasoning from how a UART works; no working example found).
- **Verdict:** not practical.

---

## 3. Swap the board

| Board | Size | Mic input | WLED Sound Reactive | What we get | Price (AliExpress, medium) |
|---|---|---|---|---|---|
| Wemos D1 mini (ESP-12F) | 34 × 26 mm | I2S on GPIO12/13/14; A0 (5 ms limit) | **No mic support** on ESP8266, receive only (certain — WLED docs) | Our own fixed-point FFT, ~8–16 bands at 16 kHz (estimate, not built) | ~$2–3 |
| ESP32-C3 SuperMini | 22.5 × 18 mm | I2S on any free GPIO | **Yes, I2S mics only, since WLED 16.0** (certain — v16.0.0 release notes "Audio Reactive support on ESP32 C3"; stock `esp32c3dev` build has `custom_usermods = audioreactive`) | 16 bands, integer FFT on C3, 22 050 Hz sampling | ~$2–4 |
| ESP32 (classic DevKit) | ~52 × 28 mm | I2S, PDM, analog (GPIO36) | Yes, full | 16 bands, float FFT | ~$4–6 |
| ESP32-S3 (SuperMini / DevKit) | 23 × 18 mm up | I2S, PDM | Yes | 16 bands | ~$4–8 |

- **FFT output in WLED** (all ESP32 variants): 16 "GEQ" bands of one byte each, volume (raw and smoothed with AGC), a peak flag, the FFT magnitude and the dominant frequency in Hz (certain — `usermods/audioreactive/audio_reactive.cpp`, WLED v16.0.1: `NUM_GEQ_CHANNELS 16`, `SAMPLE_RATE = 22050`, `samplesFFT = 512`).
- **ESP8266 limit:** WLED never ported mic capture to the ESP8266. On a D1 mini we would write the I2S reader, the FFT and AGC ourselves. That is possible (the CPU is enough for a 256-point integer FFT — estimate), but it is the most custom-code path.
- **ESP32-C3 SuperMini caveat:** many boards have a weak antenna design and fail to join Wi-Fi. The common fix is `WiFi.setTxPower(WIFI_POWER_8_5dBm)` after `WiFi.begin()` (medium — many forum reports, e.g. https://forum.arduino.cc/t/no-wifi-connect-with-esp32-c3-super-mini/1324046 ). Strapping pins to avoid: GPIO2, GPIO8 (on-board LED), GPIO9 (BOOT) (https://randomnerdtutorials.com/getting-started-esp32-c3-super-mini/ ).

### 3.1 Porting our firmware to the ESP32-C3 (rough)
Our firmware is ~4 600 lines. ESP8266-specific code sits in 6 files: `src/main.cpp`, `src/net/wifi.cpp`, `src/net/web.cpp`, `src/net/peers.cpp`, `src/led/output.cpp`, `src/fx/fx.h`. The effects, palettes and scenes are portable (they already build natively for tests).

| Change | Work |
|---|---|
| `ESP8266WiFi`, `ESP8266mDNS`, `ESP8266WebServer`, `ESP8266HTTPUpdateServer` → `WiFi`, `ESPmDNS`, `WebServer`, `HTTPUpdateServer` (Arduino-ESP32) | Mostly renames; reset-reason and RTC-memory calls differ |
| LED output: NeoPixelBus UART1 method on GPIO2 → NeoPixelBus RMT method (`NeoEsp32Rmt0Ws2812xMethod`) on a free pin | Small |
| `ICACHE_RAM_ATTR`/PROGMEM shims | Already behind `src/platform.h` |
| New: I2S mic reader + FFT task (port WLED's integer-FFT path or use `esp-dsp`) | The bulk: 1–2 evenings |
| Flash: C3 has 4 MB → OTA has plenty of room | Gain |

Estimate: **3–5 evenings** in total (medium — not attempted).

---

## 4. No new hardware on the garland

### 4.1 WLED Audio Sync protocol (the receiver we would add)
- UDP **multicast 239.0.0.1, port 11988**, one packet about every 20 ms (≤ 50/s) (certain — https://kno.wled.ge/advanced/audio-reactive/ and https://mm.kno.wled.ge/soundreactive/sync ).
- **V2 packet, 44 bytes, packed, header `"00002"`** (certain — `struct audioSyncPacket` in https://github.com/wled/WLED/blob/v16.0.1/usermods/audioreactive/audio_reactive.cpp ):

| Offset | Field | Type | Meaning |
|---|---|---|---|
| 0 | header | char[6] | `"00002\0"` |
| 6 | reserved1 / pressure | uint8[2] | unused (MoonModules: sound pressure) |
| 8 | sampleRaw | float | volume, raw or after AGC |
| 12 | sampleSmth | float | smoothed volume |
| 16 | samplePeak | uint8 | ≥ 1 = beat/peak detected |
| 17 | reserved2 / frameCounter | uint8 | optional counter |
| 18 | fftResult | uint8[16] | 16 frequency bands, 0–255 |
| 34 | reserved3 / zeroCrossingCount | uint16 | optional |
| 36 | FFT_Magnitude | float | largest FFT bin |
| 40 | FFT_MajorPeak | float | dominant frequency, Hz |

- V1 (header `"00001"`, 88 bytes) is legacy; every WLED since 0.13.3 reads V2, so we accept V2 only.
- On the ESP8266: `WiFiUDP::beginMulticast()` exists in the Arduino core; the packet is 44 bytes, so RAM cost is negligible. No existing library fits: `netmindz/WLED-sync` declares `"platforms": ["espressif32"]` only (certain — its `library.json`). Our receiver is ~150 lines.
- Router note from WLED docs: some routers drop multicast; disabling WMM/QoS helps. Fallback: unicast to the garland IP on the same port.

**Senders that exist:**

| Sender | Platform | Audio source | Link |
|---|---|---|---|
| WLED 16 with audioreactive, "Send" mode | ESP32 / C3 / S3 + mic | room mic | https://kno.wled.ge/advanced/audio-reactive/ |
| WledSRServer | Windows app | PC sound output (loopback) | https://github.com/Victoare/SR-WLED-audio-server-win |
| feed_my_wled | Python, macOS/Linux | any raw audio stream on stdin | https://github.com/chrisgott/feed_my_wled |
| WLEDAudioSync module for Chataigne | Chataigne (PC) | PC audio | https://github.com/zak-45/WLEDAudioSync-Chataigne-Module |
| WLED-sync library | ESP32 Arduino | your own project | https://github.com/netmindz/WLED-sync |

- **LedFx is not an Audio Sync sender.** It captures audio on the PC and sends finished pixel frames (E1.31/DDP) to the strip (https://www.ledfx.app/ ). Supporting it would mean a DDP pixel receiver instead — possible, but then our own effects are not used.
- **No Android sender app found** (medium — a WLED forum question on this got no working answer: https://wled.discourse.group/t/sound-reactive-wled-with-android-mobile/6821 ).

### 4.2 Phone mic through the garland web page
- `getUserMedia()` exists only in a **secure context**: HTTPS, `file://` or `localhost`. On plain http `navigator.mediaDevices` is `undefined` (certain — MDN getUserMedia page).
- The Secure Contexts spec treats only `127.0.0.0/8`, `::1` and `localhost` names as trustworthy; `.local` names and LAN IPs are not (certain — https://w3c.github.io/webappsec-secure-contexts/ ). So **`http://papa.local` is blocked in Chrome Android.**
- **Workarounds:**

| Workaround | Works? | Cost |
|---|---|---|
| Android Chrome `chrome://flags/#unsafely-treat-insecure-origin-as-secure`, add `http://papa.local`, relaunch | Likely (medium — Chromium docs name the flags page; only the command-line form needs root: https://www.chromium.org/Home/chromium-security/deprecating-powerful-features-on-insecure-origins/ ). Not tested on his phone | Per phone, once. Screen must stay on with the page open |
| HTTPS page hosted elsewhere (e.g. GitHub Pages) talking to the garland | No: an https page cannot open `ws://` or `http://` to the garland (mixed content) | — |
| HTTPS on the ESP8266 itself (BearSSL server) | Heavy: ~20+ KB RAM per TLS connection, self-signed certificate warning on every phone, slow handshakes | Not worth it |
| PC page on `http://localhost` that captures the mic and forwards to the garland | Works (localhost is secure), but then a PC is running anyway → use 4.3 | — |

**Built (2026-11-24):** the page's Sound section has the switch "This phone's microphone". The page analyses the sound (automatic gain, 16 bands, bass beat: the same maths as `tools/audio_sender.py --mic`) and sends 44-byte Audio Sync packets as binary WebSocket frames, ~40/s. Browsers allow the microphone only on secure pages, so on plain `http://papa.local` the switch (Settings → Microphone) shows one-time setup steps with tabs per browser: Chrome — `chrome://flags/#unsafely-treat-insecure-origin-as-secure` → Enabled → add the page address → Relaunch; Firefox (PC, or Beta/Nightly on Android) — `about:config` → `media.devices.insecure.enabled` and `media.getusermedia.insecure.enabled` = true; iPhone has no such setting. With no sound source, the Sound section and the "no sound source" pill lead to that group. The page asks the screen to stay on (Wake Lock) while listening.

**Music on this phone (2026-11-24):** Settings → Sound source = Off / Microphone / Music on this phone. "Music" plays songs picked from the phone inside the page (audio element → Web Audio analyser → speaker), so the garland follows the exact signal with no permission and no browser flags, iPhone included. Capturing other apps (Spotify, YouTube app) is not possible from a web page: phone browsers have no screen/audio capture (getDisplayMedia); only a native Android app with AudioPlaybackCapture (Android 10+) could, and apps may opt out.

**Where the FFT runs:** on the sender. The page uses the browser's native AnalyserNode (C++ FFT, 1024 points) and sends 16 bands ~40/s (44 bytes); the ESP8266 only reads them. Raw audio to the ESP8266 would be ~44 KB/s over Wi-Fi plus an FFT without an FPU on the CPU that renders the LEDs; WebAssembly or TypeScript would add a build step and gain nothing over the native analyser.

### 4.3 PC script capturing audio and sending UDP
- A Python script (`sounddevice` + `numpy`): read 512 samples at 22 050 Hz, FFT, group into 16 bands, AGC to 0–255, detect peaks, pack the 44-byte V2 struct with `struct.pack('<6s2sff BB16s H ff', …)`, send to 239.0.0.1:11988 every 20 ms. About 80 lines. `feed_my_wled` already does this from stdin, so we can start from it.
- Advantage over a mic: on Windows/Linux loopback capture, the garland reacts to the music itself, not to room noise or voices.

---

## 5. Recommendation

### Path 1 — Audio Sync receiver, PC as sender (do first, $0)
- **Firmware:** `src/net/audiosync.cpp` — join 239.0.0.1:11988, parse V2, keep the last packet + a timestamp (stale after 200 ms → effects fall back to "silence"). Expose `audio.volume`, `audio.peak`, `audio.bands[16]` to effects. Add 3–5 sound effects (VU meter from the centre, beat flash/sparkle, 16-band spectrum across 144 LEDs = 9 LEDs per band, volume-driven speed for existing effects).
- **Test:** WledSRServer on Windows or `feed_my_wled` on Linux.
- **Effort:** 1–2 evenings. **Why first:** it is needed by path 2 too, and it proves the effects before any soldering.

### Path 1 — built (2026-11-24): how to test
- **Receiver:** `src/net/audio.cpp` joins 239.0.0.1:11988 while on the home Wi-Fi (unicast to the garland's IP on port 11988 works too). It accepts v2 packets only (44 bytes, header `00002`). "Sound present" = a packet within the last 1 s; the state JSON carries `"audio": true/false`.
- **Effects** (look "Sound" in the filter): VU Meter (bar from the centre), Spectrum (16 bands, bass → treble), Beat Ripple (a ring per beat), Bass & Sparkle (bass pulse, treble sparks). The Sensitivity slider is the gain. With no sender each one shows a calm idle animation, and the page shows "♪ no sound source" next to the effect name.
- **Synthetic sender, no extra installs** — 120 BPM beat with sweeping bands:
  `python3 tools/audio_sender.py --seconds 30`
- **Real sound from the PC** (microphone, or a monitor/loopback input for music playing on the PC):
  `pip install sounddevice numpy` then `python3 tools/audio_sender.py --mic`
- If multicast does not reach the garland (some routers drop it on Wi-Fi), send to it directly: `--to 192.168.0.77`.
- A WLED device with a microphone and Audio Sync "Send" enabled works the same way, without the PC.

### Path 2 — "Ear" box: ESP32-C3 SuperMini + INMP441 with stock WLED (recommended hardware)
**Parts:**

| Part | Approx. price |
|---|---|
| ESP32-C3 SuperMini | $2–4 |
| INMP441 I2S mic module (6 pins) | $1.5–3 |
| USB-C cable + any 5 V phone charger | have |
| Small box / heat-shrink | $0–1 |
| **Total** | **~$4–8** |

**Wiring (INMP441 → C3 SuperMini):**

| INMP441 pin | C3 SuperMini pin | Why |
|---|---|---|
| VDD | 3V3 | mic is 1.8–3.3 V |
| GND | GND | |
| L/R | GND | mic sends on the left channel (WLED docs) |
| SCK (bit clock) | GPIO4 | any free pin; avoids strapping pins 2/8/9 |
| WS (word select) | GPIO5 | free pin |
| SD (data out) | GPIO6 | free pin |

```
 INMP441                 ESP32-C3 SuperMini            5 V USB charger
 ┌───────┐               ┌──────────────┐               │
 │ VDD ──┼──────────────►│ 3V3          │◄── USB-C ─────┘
 │ GND ──┼──────┬───────►│ GND          │
 │ L/R ──┼──────┘        │              │
 │ SCK ──┼──────────────►│ GPIO4        │
 │ WS  ──┼──────────────►│ GPIO5        │
 │ SD  ──┼──────────────►│ GPIO6        │
 └───────┘               └──────────────┘
```

**Setup:** flash `WLED_16.0.1_ESP32-C3.bin` from https://github.com/wled/WLED/releases/tag/v16.0.1 (web installer or esptool) → Config → Usermods → AudioReactive: enable, Microphone type "Generic I2S", SD 6, WS 5, SCK 4 → Sync: "Send", port 11988. If Wi-Fi will not connect, lower TX power (WLED Wi-Fi settings) — the C3 SuperMini antenna issue (§3).
- **Why it wins:** no change to the garland, no firmware port, no custom FFT; WLED's AGC and beat detection are mature; one ear drives every garland on the network. Place it near the speaker.
- **Cost:** ~$5 and 6 solder joints.

### Path 3 — Mic inside the garland (only if a separate box is unwanted)
Replace the ESP-01S with an ESP32-C3 SuperMini, wire the INMP441 as in path 2, LED data → GPIO7 (WS2812 accepts 3.3 V data from the ESP-01S today, so the same holds). Power the C3 from the strip's 5 V into its `5V` pin. Port the firmware (§3.1, 3–5 evenings).

### Not recommended
- KY-038 on GPIO3: blinks on claps, no music feel.
- Soldering TOUT on the ESP-01S: hard, and the 5 ms ADC limit kills audio anyway.
- D1 mini + INMP441: works in principle, but we would write I2S, FFT and AGC from scratch with no WLED code to reuse — path 2 is cheaper in time.
- Phone mic page: needs a Chrome flag on each phone and the screen kept on.
