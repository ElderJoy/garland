# 40 — ESP8266 garland firmware: best practices and pinned stack

Researched 2026-11-24 (Europe/Kyiv). Target: ESP-01S (1 MB flash, ~80 KB RAM), one WS2812 strip (up to ~600 LEDs) on GPIO2, custom web UI over WebSocket, captive-portal setup, mDNS, UDP peer discovery, LittleFS JSON settings, OTA as a nice-to-have.

Certainty words: **certain** = read in source code or official docs · **likely** = strong secondary evidence or field use · **medium** = reasoned from evidence, not measured on this hardware.

## Summary

**Pinned stack (recommended):**

| Part | Pin | Why |
|---|---|---|
| PlatformIO platform | `espressif8266@4.2.1` | Latest release (2023-07-19); bundles core 3.1.2 (`framework-arduinoespressif8266 ~3.30102.0`) |
| Arduino core | 3.1.2 | Latest stable (2023-03-20); master is active but unreleased (138 commits ahead) |
| lwIP | default `PIO_FRAMEWORK_ARDUINO_LWIP2_LOW_MEMORY` | MSS 536, lowest RAM; enough for a UI and WebSocket |
| CPU | `board_build.f_cpu = 160000000L` | Mains-powered; faster rendering and JSON; WLED does the same on ESP-01 |
| Flash map | `eagle.flash.1m64.ld` | 64 KB LittleFS, ~470 KB max image for OTA |
| HTTP + WS | core `ESP8266WebServer` + `links2004/WebSockets@2.7.2` | Both maintained; the async TCP layer for ESP8266 is archived with an open heap-corruption bug |
| LEDs | `makuna/NeoPixelBus@2.8.4`, `NeoEsp8266Uart1Ws2812xMethod` (≤ ~300 LEDs) or `NeoEsp8266AsyncUart1Ws2812xMethod` (600 LEDs) | Hardware UART1 on GPIO2, no interrupt blocking |
| JSON | `bblanchon/ArduinoJson@7.4.3` | Maintained; fine on a 32-bit MCU |
| Wi-Fi setup | own captive portal (core `DNSServer` + the same web server) | Smaller, one web stack, custom UI anyway |
| Discovery | UDP broadcast beacon + `/api/peers`; mDNS only to announce own name | LEAmDNS has open heap and responder bugs |
| UI build | `vite@8.3.8` + `vite-plugin-singlefile@2.3.4`, vanilla JS or `preact@11.2.0`, gzip to a PROGMEM header in a PlatformIO pre-script | One file, versioned with firmware |

**Biggest risks found:** ESPAsyncTCP (the ESP8266 TCP layer under ESPAsyncWebServer) is archived; a heap use-after-free on malformed requests (port scans) is open and the maintainer will not fix it (certain — ESP32Async/ESPAsyncWebServer#511). `WiFi.mode()` / `WiFi.begin()` disable UART interrupts, which corrupts a frame of the async UART LED method (certain — core source). A power-cycle counter cannot live in RTC memory, which is lost at power-off (certain — library sources).

---

## 1. Arduino-ESP8266 core and PlatformIO platform

### Versions (certain — GitHub API, 2026-11-24)

| Item | Latest | Date | Activity |
|---|---|---|---|
| esp8266/Arduino release | **3.1.2** | 2023-03-20 | master pushed 2026-11-18; 138 commits after 3.1.2, no new release |
| platformio/platform-espressif8266 | **v4.2.1** | 2023-07-19 | last push 2025-09-08 |
| Framework package in 4.2.1 | `framework-arduinoespressif8266 ~3.30102.0` (= core 3.1.2) | — | from `platform.json` |
| Toolchain in 4.2.1 | `toolchain-xtensa ~2.100300.220621` (GCC 10.3) | — | from `platform.json` |

Recommendation: `platform = espressif8266@4.2.1`. Do not track core master in production: it is unreleased. Use it only if a specific post-3.1.2 fix is needed (via `platform_packages = platformio/framework-arduinoespressif8266 @ https://github.com/esp8266/Arduino.git#<sha>`, as ESPurna does in `/home/dmitry/dev/my/proj/espurna/code/platformio.ini:168`).

### Known issues relevant to this project (certain — issue tracker)

- **#9343 (open, 2026-11)** LEAmDNS `_parseResponse` keeps every answer record of a packet on the heap; a large answer can abort with out-of-memory.
- **#7448 (open)** mDNS responder stops responding.
- **#9046 (open)** mDNS name not resolved on iOS 17.
- **#8950 (open)** Problematic Wi-Fi connection to certain AP types.
- **#7398 (open)** Large stack use in core and mDNS libraries.
- 3.1.2 notes add a warning when a `String` buffer is reallocated too often (#8821, #8849) and show the exception cause on soft-WDT (#8851). Source: https://github.com/esp8266/Arduino/releases/tag/3.1.2

### lwIP variant (certain — core docs + PlatformIO build script at tag 3.1.2)

- Only lwIP v2 exists on core 3.x (`doc/ideoptions.rst`: "Only lwIP-v2 is available on cores v3+").
- PlatformIO flags read by `tools/platformio-build.py`: `PIO_FRAMEWORK_ARDUINO_LWIP2_LOW_MEMORY` (default: MSS 536, features on, no IPv6), `..._LWIP2_HIGHER_BANDWIDTH` (MSS 1460), `..._LOW_MEMORY_LOW_FLASH` / `..._HIGHER_BANDWIDTH_LOW_FLASH` (features off: no IP forwarding, no fragmentation, no AutoIP, no SACK-out, no listen backlog), and two IPv6 variants.
- **Trap:** the old v1.4 name `PIO_FRAMEWORK_ARDUINO_LWIP_HIGHER_BANDWIDTH` (still in WLED's `platformio.ini:211`) matches no branch in the 3.1.2 script, so it silently falls to the default LOW_MEMORY variant.
- **Pick:** default `LWIP2_LOW_MEMORY`. A 30 KB gzipped page over MSS 536 takes ~57 segments; on a LAN that is well under a second. HIGHER_BANDWIDTH raises per-connection send buffers (`TCP_SND_BUF = 2 × MSS`), which costs RAM for each open socket (likely). Keep features on: the listen backlog protects the server from connection floods.

### CPU 160 MHz (medium)

- Core docs: "Any ESP82xx can run at 80 or 160MHz"; TLS docs recommend 160 MHz.
- Gains: effect rendering, JSON, gzip-free page serving and WebSocket framing run about 2× faster. The WS2812 wire rate is set by the UART baud, so it does not change.
- Costs: higher current draw (tens of mA; negligible next to LED current on a mains-powered garland) and slightly more heat.
- Field use: WLED sets `board_build.f_cpu = 160000000L` on its ESP-01 1 MB build (`platformio.ini:745`).
- **Pick:** 160 MHz.

### Flash layout for 1 MB (certain — `tools/sdk/ld/*.ld` and `tools/boards.txt.py:1430-1455`)

Fixed tail: 4 KB EEPROM + 4 KB RF calibration + 12 KB SDK Wi-Fi config. The OTA rule in `boards.txt.py` is `max_ota_size = min(max_upload_size, fs_start / 2)`: the running image and the new image must both fit below the filesystem.

| ldscript | LittleFS | Max image (no OTA) | Max image with OTA |
|---|---|---|---|
| `eagle.flash.1m.ld` | none | 1,023,984 B | ~502 KB |
| **`eagle.flash.1m64.ld`** | 64 KB (16 × 4 KB blocks) | 958,448 B | **481,280 B (~470 KB)** |
| `eagle.flash.1m128.ld` | 128 KB | 892,912 B | 448,512 B (~438 KB) |
| `eagle.flash.1m160.ld` | 160 KB | 860,144 B | 432,128 B |
| `eagle.flash.1m256.ld` | 256 KB | 761,840 B | 382,976 B (~374 KB) |
| `eagle.flash.1m512.ld` | 512 KB (8 KB blocks) | 499,696 B | 251,904 B |

**Pick: `eagle.flash.1m64.ld`.** Embed the gzipped UI in the firmware image (section 7). LittleFS then holds only settings and the peer cache (a few KB), and OTA updates firmware and UI together. A typical core + Wi-Fi + web server + WebSocket + mDNS + NeoPixelBus + ArduinoJson image is about 350–420 KB (medium — not built yet). That fits the 470 KB OTA ceiling. Add a CI size check that fails above ~460 KB. For comparison, WLED's ESP-01 build uses `1m128` and disables OTA (`-D WLED_DISABLE_OTA`), because its image is too big.

OTA mechanism: the core's `ESP8266HTTPUpdateServer` (an upload form at `/update`) or a custom upload handler calling `Update.begin(size)`. `ESP.getFreeSketchSpace()` gives the space before upload (certain — `doc/ota_updates/readme.rst`). ArduinoOTA (espota on UDP 8266) is optional; it needs more RAM and is only for development.

## 2. Web server and WebSocket

### Status (certain — GitHub API and issues)

| Library | State | Latest | Note |
|---|---|---|---|
| me-no-dev/ESPAsyncWebServer | **archived** (2025-01-20) | — | moved to ESP32Async |
| me-no-dev/ESPAsyncTCP | **archived** | — | moved to ESP32Async |
| mathieucarbou/ESPAsyncWebServer | **archived** (2025-01-21) | v3.6.0 | moved to ESP32Async |
| ESP32Async/ESPAsyncWebServer | active (push 2026-11-15) | **v3.12.1** (2026-09-12); `library.json` on main says 3.13.0 | lists ESP8266 support; ESP8266 CI workflow exists |
| ESP32Async/ESPAsyncTCP | **archived** (2025-01-21) | v2.0.0 (2025-01-20) | still the ESP8266 dependency of ESPAsyncWebServer |
| ESP32Async/AsyncTCP | active | v3.6.1 (2026-11-14) | ESP32 / LibreTiny only; PR #122 "Prototype ESP8266 support" still open (updated 2026-11-13) |
| Links2004/arduinoWebSockets | active (push 2026-09-22) | **2.7.2** (2025-12-20) | sync, works over the core's `WiFiServer` |
| core ESP8266WebServer | maintained with the core | 3.1.2 | sync |

### ESP8266-specific defects of the async stack (certain — issues)

- **#511 (open, 2026-11-11)** `AsyncWebServerRequest::abort()` → `AsyncClient::abort()` in ESPAsyncTCP corrupts the heap (use-after-free plus a wrong return value to lwIP). It is triggered by malformed requests: a NUL byte in the headers, or a TLS ClientHello on port 80. Network scanners (`nmap -sV`, router "device discovery", Fing) send exactly this. The maintainer replied: "ESP32Async [ESPAsyncTCP] is archived. We do not work on that anymore. Users will have to fix / apply the patch themselves." https://github.com/ESP32Async/ESPAsyncWebServer/issues/511
- **#343** v3.9.0 broke ESP8266 large or flash responses (fixed in a later release, closed 2025-11-26). **#364** v3.9.4 SSE crash on rapid reloads (closed 2026-01). Regressions on ESP8266 keep appearing because ESP32 is the primary target (likely).
- AsyncWebSocket ESP8266 defaults: `WS_MAX_QUEUED_MESSAGES 8`, `DEFAULT_MAX_WS_CLIENTS 4` (`src/AsyncWebSocket.h`). You must call `cleanupClients()` and drop frames when `queueIsFull()`, or the heap drains under a broadcast storm.

### Sync option facts (certain — source)

- arduinoWebSockets: `WEBSOCKETS_SERVER_CLIENT_MAX = 5`, `WEBSOCKETS_MAX_DATA_SIZE = 15 KB` (override with `-DWEBSOCKETS_MAX_DATA_SIZE=2048`). Its `onValidateHttpHeader()` allows an Origin check. It runs on its own port (convention 81), next to ESP8266WebServer on 80.
- ESP8266WebServer serves one HTTP client at a time. `streamFile()` / `send_P()` block `loop()` while the body is written.

### Trade-off

| | Option | What happens | What it costs |
|---|---|---|---|
| **A** | Sync: ESP8266WebServer + WebSockets 2.7.2 | Every layer is maintained; malformed input only closes a socket; heap use is predictable; WebSocket runs on port 81 | The page download (~25 KB) blocks `loop()` for ~100–300 ms, so the animation freezes once per page load (medium). Mitigate with `Cache-Control: max-age=31536000` + `ETag` per firmware build, so the page is fetched once per version. |
| **B** | ESP32Async/ESPAsyncWebServer 3.12.1 + ESPAsyncTCP 2.0.0 | Non-blocking serving, WebSocket on the same port, nicer API | Runs on an archived TCP layer with an open heap-corruption bug. You must vendor ESPAsyncTCP with the #511 patch and keep up with ESP8266 regressions yourself. |
| **C** | B, but on WLED's fork (`Aircoookie/ESPAsyncWebServer@ac44e32` + `ESPAsyncTCP@1.2.2`) | Field-proven on thousands of ESP8266 WLED installs | A frozen fork; #511 status in it is unknown |

**Pick: A** (medium — the code facts are certain; the stall length is not measured). The garland serves one small page rarely, and then talks over one WebSocket. Robustness against stray traffic outweighs the one-time stall. Switch to B with a patched, vendored ESPAsyncTCP only if the stall turns out visible and annoying.

Rules for either option:
- Send state as small binary or compact JSON frames (< 256 B); limit to ~20 frames/s per client; drop, never queue, when the client is slow.
- Allow at most 4 WebSocket clients. Close the oldest on overflow.
- Check `ESP.getMaxFreeBlockSize()` before building a large response. Refuse (HTTP 503) when it is below ~4 KB.

## 3. LED output (NeoPixelBus)

### Versions (certain)
- `makuna/NeoPixelBus` **2.8.4** (2025-05-02; repo pushed 2026-02-16). Notes: RP2040/ESP32 work, misc fixes; nothing ESP8266-breaking.
- `FastLED/FastLED` **3.10.10** (2026-11-20), very active.

### ESP8266 methods (certain — wiki `ESP8266-NeoMethods.md` and `src/internal/methods/NeoEsp8266UartMethod.h`)

| Method | Pin | RAM for 600 RGB LEDs | CPU | Notes |
|---|---|---|---|---|
| `NeoEsp8266Uart1Ws2812xMethod` (sync) | GPIO2 only | 1,800 B (1 buffer, `pixels × 3`) | Blocks in `Show()` until all but ~10 pixels are in the 128-byte FIFO | No interrupts used (`UpdateUart()` busy-fills the FIFO); `Serial` (UART0) stays usable |
| `NeoEsp8266AsyncUart1Ws2812xMethod` | GPIO2 only | 3,600 B (2 swapped buffers) | Near zero; the UART ISR feeds the FIFO | **`Serial` and `Serial1` unusable** (one ISR for both UARTs); `Pixels()` pointer changes after each `Show()` |
| `NeoEsp8266DmaWs2812xMethod` (I2S) | GPIO3 (RX) only | 1,800 + 7,200 B (DMA buffer = 4 × data) | Near zero | Not usable here: the strip is on GPIO2 |
| BitBang | any | 1,800 B | Full, interrupts off | Not recommended with Wi-Fi (wiki) |

### Wi-Fi interaction (certain — core source + NeoPixelBus discussion #532)

- The core wraps SDK calls in `ETS_UART_INTR_DISABLE()` … `ETS_UART_INTR_ENABLE()`: `WiFi.mode()` (`ESP8266WiFiGeneric.cpp:438`), `WiFi.begin()` config and `wifi_station_connect()` (`ESP8266WiFiSTA.cpp:196, 207`), plus spots in `ESP8266WiFiAP.cpp:154, 288` and `ESP8266WiFiSTA.cpp:243, 423, 462`.
- Effect: with the **AsyncUart** method, a frame in flight stalls while UART interrupts are masked. The FIFO drains, the gap exceeds the 50–300 µs latch time, and the strip latches a partial or shifted frame. Reported in https://github.com/Makuna/NeoPixelBus/discussions/532 (2021-11-19, SK6812 on `NeoEsp8266AsyncUart1`). The maintainer (Makuna) said the UART methods "have a lot of caveats" and asked for a wiki note; none was added.
- The **sync Uart1** method is immune (medium, from source): it fills the FIFO from `loop()` context, and the Wi-Fi calls also run from `loop()`, so they cannot interleave. The remaining risk: an ISR or NMI longer than ~300 µs (the FIFO depth of ~10 pixels) during `Show()` underflows the FIFO. Wi-Fi ISRs are normally shorter.
- Mitigation for AsyncUart: call `Show()` only when `CanShow()` is true. After any `WiFi.mode/begin/softAP/disconnect` call, re-send the frame. At 30+ fps the next frame overwrites a glitched one within 33 ms.

### Timing and FPS (certain — wiki FAQ #5)

Wire time = `pixels × 30 µs + 300 µs latch` (RGB, 800 kbps).

| LEDs | Wire time | Max FPS | CPU blocked per frame (sync Uart1) |
|---|---|---|---|
| 300 | 9.3 ms | ~107 | ~8.7 ms (at 50 fps: ~44 % of CPU) |
| 600 | 18.3 ms | ~54 | ~17.7 ms (at 40 fps: ~71 % of CPU) |

**Pick:** sync `NeoEsp8266Uart1Ws2812xMethod` up to ~300 LEDs. For 600 LEDs use `NeoEsp8266AsyncUart1Ws2812xMethod`, log over the network (WebSocket or UDP syslog) instead of `Serial`, and apply the re-send rule above. Make the method a build-time choice. Target 40 fps for 600 LEDs and 50–60 fps for 300.

### Frame pacing (medium — standard practice)
- Fixed-timestep scheduler: `if ((uint32_t)(micros() - next) < 0x80000000) { render(); if (bus.CanShow()) bus.Show(); next += period; }`. Re-anchor `next` if it fell more than one frame behind, so no burst follows a stall.
- Skip `Show()` when the frame did not change (static colors). This saves CPU and Wi-Fi airtime.
- Brightness and current limiter: 600 LEDs at full white draw ~36 A (60 mA each). Compute the frame's estimated current and scale it down to the configured PSU budget before `Show()`. WLED's "ABL" does the same.
- Boot: GPIO2 must be high at boot (strapping pin), and on ESP-01S it also drives the blue LED. The ROM may toggle it during boot, so a short flash of garbage on the first pixels is possible (likely). Call `Begin()` + `ClearTo(0)` + `Show()` first thing in `setup()`.

### FastLED comparison (certain for facts, medium for verdict)
- Default ESP8266 clockless driver: bit-bang via the cycle counter. `FASTLED_ALLOW_INTERRUPTS=1` by default, with `FASTLED_INTERRUPT_RETRY_COUNT=2` frame retries when an ISR or NMI breaks timing. Long ISRs still degrade the signal (FastLED `src/platforms/esp/8266/README.md`). This causes the classic "FastLED flicker with Wi-Fi" reports.
- A UART1 (GPIO2) driver at 3.2 Mbaud now exists (`fl::UARTController_ESP8266` / `fl::Bus::UART`). It landed 2026-10-26 (#4917) and was re-plumbed in #4944 (2026-10-27): weeks old, unproven in the field.
- **Verdict:** NeoPixelBus. FastLED's color math (`lib8tion`, palettes) is good, but you can copy the few helpers you need.

## 4. Wi-Fi provisioning

### Libraries (certain — GitHub API)
| Library | Latest | Activity | Fit |
|---|---|---|---|
| tzapu/WiFiManager | v2.0.17 (2024-03-02) | master pushed 2026-02-25 | Sync, its own ESP8266WebServer and its own UI. Adds tens of KB of flash (likely). |
| alanswx/ESPAsyncWiFiManager | no releases | last push 2023-01-05 | Stale; depends on the archived async stack |
| Own portal | — | — | ~200 lines: `DNSServer` + routes on the same server as the main UI |

**Pick: own portal.** The UI is custom anyway, a second web stack wastes flash, and the portal logic is small.

### Captive-portal detection probes (certain for URLs — SANS ISC 2026-07-21, Mozilla docs)

| OS | Probe | "Online" answer (must NOT send this while in setup) |
|---|---|---|
| Android | `connectivitycheck.gstatic.com/generate_204`, `connectivitycheck.android.com/generate_204`, `clients3.google.com/generate_204` | 204, empty body |
| Chrome / ChromeOS | `www.gstatic.com/generate_204` | 204 |
| iOS / macOS | `captive.apple.com/hotspot-detect.html` (+ `/library/test/success.html`) | 200, body `<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>` |
| Windows 10+ | `www.msftconnecttest.com/connecttest.txt` (+ DNS `dns.msftncsi.com`) | 200 `Microsoft Connect Test` |
| Windows ≤ 8.1 | `www.msftncsi.com/ncsi.txt` | 200 `Microsoft NCSI` |
| Firefox | `detectportal.firefox.com/canonical.html`, `/success.txt` | 200 canonical body |

Correct portal behaviour (likely — common practice, confirmed by OS logic above):
1. Soft-AP `192.168.4.1/24`. `DNSServer` on port 53 answers **every** name with `192.168.4.1` (`dnsServer.start(53, "*", apIP)`); call `processNextRequest()` every loop.
2. HTTP: any request whose `Host` header is not `192.168.4.1` (or the device's own name) gets **`302 Location: http://192.168.4.1/`** with an empty body. This covers every probe above. Android sees "not 204" and shows "Sign in to network"; iOS sees "not Success" and opens the mini-browser; Windows sees the wrong body and opens the browser.
3. Make the setup page a plain HTML form POST that works without JavaScript. The iOS mini-browser (CNA) is limited and closes when the network changes (medium).
4. After saving: try STA in `WIFI_AP_STA` mode and show the result on the page (new IP, `http://garland.local`). Keep the AP up ~60 s, then switch to `WIFI_STA`.
5. Single radio: in AP+STA mode the soft-AP is forced onto the STA channel. Scanning or connecting can briefly drop portal clients (likely — known ESP8266 behaviour).

### Persistence and flash wear (certain — core docs and source at 3.1.2)
- Since core 3.0, `_persistent = false` by default (`ESP8266WiFiGeneric.cpp:88` at tag 3.1.2) and Wi-Fi is off at boot (PR #7902). Still call `WiFi.persistent(false)` explicitly. Store SSID and password in your own LittleFS settings, so `WiFi.begin()` never rewrites the SDK config sectors (flash-wear issue #1054).
- Do not call `enableWiFiAtBootTime()`.

### Reconnect strategy (medium)
- `WiFi.setAutoReconnect(true)` + `WiFi.mode(WIFI_STA)` + `WiFi.begin(ssid, pass)` **once**. The SDK retries by itself. Do not call `WiFi.begin()` in a loop: each call resets the association and masks UART interrupts (section 3).
- Use `WiFi.onStationModeGotIP` / `onStationModeDisconnected` handlers. Keep the returned `WiFiEventHandler` objects, or the handlers unregister.
- If the device has been disconnected for more than 2 minutes, start a fallback AP (`garland-<id>`, captive portal) in AP+STA. Keep STA retrying, and drop the AP 60 s after STA reconnects.
- Optional: `WiFi.setSleepMode(WIFI_NONE_SLEEP)`. Modem sleep adds 100+ ms latency to WebSocket traffic, and the garland is mains-powered (likely).

## 5. Peer discovery and cross-garland control

### mDNS (LEAmDNS) (certain for issues, medium for verdict)
- The responder (announcing `garland.local` / `garland-<id>.local` plus `_http._tcp`) works, but needs `MDNS.update()` every loop. Open issues: #9343 heap abort on large answers, #7448 responder stops, #9046 iOS 17 resolution.
- Browsing services from the ESP (`MDNS.queryService`) blocks and parses whole answer packets on the heap (#9343). **Do not browse from the device.**
- Leader rule: on each peer-table change, the device with the lowest chip ID among live peers (seen < 30 s ago) claims `garland`; all others use `garland-<id>`. On a change, call `MDNS.setHostname()` and re-announce. Clients may cache the old `garland.local` → IP mapping for the host TTL (~2 min) (medium).

### UDP beacon (pick)
- Every 5 s (plus once at boot and on IP change), broadcast to `255.255.255.255:<port>` (e.g. 4210) a compact JSON beacon: `{"v":1,"id":"a1b2c3","name":"Kitchen","ip":"192.168.1.23","ws":81,"leds":300,"fw":"1.2.0"}` (< 120 B).
- Each device keeps a fixed-size peer table (e.g. 16 entries, static array, no heap) with a 20 s TTL.
- Broadcast is enough on a flat home LAN. Multicast (IGMP) adds router dependency for no gain (medium). Failure mode: routers with "AP / client isolation" or some mesh systems drop client-to-client broadcast. Provide a manual "add peer by IP" field, persisted in settings.

### How the page learns peers
- The browser cannot browse mDNS. The page calls `GET /api/peers` on its own host, which returns the device's peer table (including itself).
- The page opens one WebSocket per garland: `ws://<peer-ip>:81/`. Use **IP addresses**, not `.local` names: `.local` resolution in browsers varies (Android in particular) (medium).

### Cross-origin rules (certain — RFC 6455 behaviour, Chrome LNA docs)
- WebSocket is not subject to CORS. The browser sends an `Origin` header and the server decides. In `onValidateHttpHeader`, accept only origins whose host is a private IPv4 (`10/8`, `172.16/12`, `192.168/16`), `*.local`, or `192.168.4.1`. This blocks cross-site WebSocket hijacking from internet pages.
- `fetch()` from garland A's page to garland B's `/api/*` is subject to CORS. Reply `Access-Control-Allow-Origin: *` (or the reflected allowed origin) on GET. Answer the `OPTIONS` preflight that a POST with `Content-Type: application/json` triggers. Simpler: send all control over WebSocket, and keep cross-origin HTTP to plain GETs.
- Chrome Local Network Access (HTTP enforcement shipped in 2025; WebSocket enforcement announced). It gates requests that cross to a *more* private address space: public → local needs `local-network`; public or local → loopback needs `loopback-network`. A page served from a garland (`local`) talking to another garland (`local`) does not cross a boundary, so no prompt is expected (medium — the doc states the lattice rule but not this exact case). `.local` names count as local. Mixed content is not an issue, because everything is `http://` / `ws://`. Source: https://developer.chrome.com/docs/modern-web-guidance/guides/security/local-network-access

## 6. Robustness patterns

### Heap and strings (certain for APIs, medium for thresholds)
- Expect ~45–50 KB free heap after Wi-Fi + server start (medium). The real limit is the largest free block: `ESP.getMaxFreeBlockSize()`, `ESP.getHeapFragmentation()`. Report both in `/api/status`. Reboot at a quiet moment if the largest block stays below ~4 KB for 60 s.
- No `String` in hot paths or long-lived objects. Use fixed `char[]` buffers, `snprintf_P`, `F()` / `PSTR()`, and static arrays for the peer table and WebSocket client slots. Allocate the LED buffers once at boot. Change LED count only by reboot, so the buffer never reallocates.
- Keep all constant strings and the UI in flash (PROGMEM). VTables stay in flash (`VTABLES_IN_FLASH`, the PlatformIO default).

### ArduinoJson v7 vs v6 (certain for facts — arduinojson.org v7 announcement)
- v7 (`7.4.3`, 2026-03-02; repo active) has a single `JsonDocument` that always allocates on the heap in 1 KB pools; `deserializeJson()` calls `shrinkToFit()`. Code size grows sharply only on 8-bit AVR (+41 %); on 32-bit boards it is ~2 %. The advice to stay on v6 is aimed at 8-bit boards.
- **Pick: 7.4.3.** Parse settings once at boot and on save. Parse WebSocket commands with a `DeserializationOption::Filter` and a short-lived document. Never keep a `JsonDocument` alive. Hot-path state frames: write them with `snprintf` or as binary, without ArduinoJson.

### Watchdog and yield (certain for rules — core FAQ `a02-my-esp-crashes.rst`)
- The soft WDT fires if `loop()` does not return or `yield()` for ~3 s; the hardware WDT fires after ~6–8 s (medium for exact values). Keep every loop pass under ~50 ms. With a 600-LED sync `Show()` (18 ms), nothing else heavy may run in the same pass.
- Never call `delay()` / `yield()` inside an ISR or an async or Wi-Fi event callback (FAQ). Set a flag and act in `loop()`.

### Safe mode after boot loops (certain — ESPurna reference implementation)
- ESPurna keeps a stability counter in RTC user memory: +1 at boot, reset after `SYSTEM_CHECK_TIME = 60 s` of uptime. At `SYSTEM_CHECK_MAX = 3` it boots a minimal service set. Code: `/home/dmitry/dev/my/proj/espurna/code/espurna/system.cpp:902-1060`, config `/home/dmitry/dev/my/proj/espurna/code/espurna/config/general.h:201-206`.
- For the garland: count only crash resets (`ESP.getResetInfoPtr()->reason` is `REASON_EXCEPTION_RST`, `REASON_SOFT_WDT_RST` or `REASON_WDT_RST`). At 3 crashes within 60 s each, enter safe mode: LEDs off, effects off, peers off, AP + STA, web UI + OTA upload only.

### Wi-Fi reset by quick power cycles (certain for the trap)
- RTC memory survives a reset but **not power loss**. `datacute/DoubleResetDetector` (v1.0.3, 2020) uses `ESP.rtcUserMemoryRead/Write` (`src/DoubleResetDetector.cpp:44`), so it detects reset-button presses only. `khoih-prog/ESP_DoubleResetDetector` (archived 2022-12-05) and `ESP_MultiResetDetector` (archived) support LittleFS or EEPROM storage, but are unmaintained, and the README itself calls RTC "unadvised".
- **Pick: own ~40 lines in flash.** At boot, read a counter (a tiny LittleFS file `/pc` or one raw flash word). Increment and write it. After 5 s of uptime, write 0. At ≥ 3 (three power-ons each shorter than 5 s), wipe the Wi-Fi credentials and start the portal. Cost: 2 small writes per boot, negligible wear with LittleFS wear levelling. Blink a confirmation on the strip.

### Settings writes (certain for LittleFS properties, medium for timings)
- Debounce: mark settings dirty and write 3 s after the last change. Write immediately before a planned reboot. Compare against the last saved bytes and skip identical writes.
- Atomic save: write `/cfg.tmp`, then `LittleFS.rename("/cfg.tmp", "/cfg.json")`. LittleFS is power-loss resilient and rename is atomic. On boot, if `/cfg.json` fails to parse, fall back to defaults and keep the bad file as `/cfg.bad`.
- Never save on every slider tick: live control stays in RAM, and only the debounced final value is persisted.

## 7. Web UI build and embedding

### Tooling (certain — npm registry, 2026-11-24)
| Package | Version | Note |
|---|---|---|
| `vite` | 8.3.8 | |
| `vite-plugin-singlefile` | 2.3.4 (modified 2026-10-17) | peer `vite ^5.4.21 \|\| ^6 \|\| ^7 \|\| ^8` |
| `preact` | 11.2.0 (11.0.0 released 2026-09-30) | |
| `alpinejs` | 3.17.5 | |
| `petite-vue` | 0.4.1, last publish 2022-05-12 | stale: avoid |

### Measured framework weight (certain — measured `gzip -9` on the published dist files)
| Framework | gzip |
|---|---|
| Preact 11.2.0 core | 5.0 KB |
| Preact hooks | +1.6 KB |
| petite-vue 0.4.1 | 7.1 KB |
| Alpine 3.17.5 | 19.9 KB |
| Vanilla | 0 KB |

A hand-written control UI (garland list, color picker, effect list, sliders, settings, setup) is typically 10–25 KB gzipped with vanilla JS or Preact (medium). Alpine alone would eat most of a 20 KB budget.

**Pick:** vanilla JS (ES2020) with a ~50-line store and render helper. Move to Preact 11 + hooks (+6.6 KB) only if the UI grows past ~4 views. No CSS framework: hand-written CSS with custom properties.

### Pipeline (pick)
1. `web/` → `vite build` with `viteSingleFile()` → `dist/index.html` (inlines JS and CSS). Set `build.target: 'es2020'` and `cssCodeSplit: false`; inline icons as SVG.
2. PlatformIO `extra_scripts = pre:tools/embed_ui.py`. If `web/` is newer than the output, run `npm ci && npm run build`; gzip with level 9 (or `zopfli`, ~5 % smaller); write `src/generated/ui_index.h` with `static const uint8_t UI_INDEX_GZ[] PROGMEM = {…}; constexpr size_t UI_INDEX_GZ_LEN = …; #define UI_ETAG "\"<sha1-8>\""`. Commit nothing generated; CI builds it.
3. Serve: `server.sendHeader("Content-Encoding","gzip"); server.sendHeader("Cache-Control","max-age=31536000"); server.sendHeader("ETag", UI_ETAG)`. Return `304` when `If-None-Match` matches, then `send_P(200, "text/html", UI_INDEX_GZ, UI_INDEX_GZ_LEN)`. The page is downloaded once per firmware version.
4. Fallback without Node: hand-written `index.html` + the same Python pre-script doing gzip only.
5. Keep the setup (portal) page as a separate tiny gzipped form (~2 KB), also embedded, that works without JS.

## Proposed `platformio.ini` core

```ini
[env:esp01s]
platform = espressif8266@4.2.1
board = esp01_1m
framework = arduino
board_build.f_cpu = 160000000L
board_build.ldscript = eagle.flash.1m64.ld
board_build.filesystem = littlefs
build_flags =
  -DPIO_FRAMEWORK_ARDUINO_LWIP2_LOW_MEMORY
  -DVTABLES_IN_FLASH
  -DWEBSOCKETS_MAX_DATA_SIZE=2048
  -DNDEBUG
lib_deps =
  makuna/NeoPixelBus@2.8.4
  links2004/WebSockets@2.7.2
  bblanchon/ArduinoJson@7.4.3
extra_scripts = pre:tools/embed_ui.py
monitor_speed = 115200
```
(The registry names `links2004/WebSockets` and `makuna/NeoPixelBus` are likely correct; check them on the first `pio pkg install`.)

## Open points (not settled by research)
- The real image size of the pinned stack: build a skeleton and check it against the 470 KB OTA ceiling.
- The visible length of the page-load animation stall with the sync server: measure on hardware. If annoying, take option B from section 2 with a patched, vendored ESPAsyncTCP.
- AsyncUart1 glitch frequency at 600 LEDs during Wi-Fi reconnects: measure with a reconnect test loop.

## Sources

Repositories and releases (activity read via GitHub API on 2026-11-24):
- https://github.com/esp8266/Arduino/releases/tag/3.1.2 — core 3.1.2 notes
- https://github.com/esp8266/Arduino/blob/3.1.2/tools/platformio-build.py — lwIP flag handling
- https://github.com/esp8266/Arduino/blob/master/tools/boards.txt.py — flash map, OTA size formula
- https://github.com/esp8266/Arduino/tree/master/tools/sdk/ld — 1 MB ldscripts
- https://github.com/esp8266/Arduino/blob/master/doc/ideoptions.rst — lwIP variants, CPU
- https://github.com/esp8266/Arduino/blob/master/doc/esp8266wifi/generic-class.rst — persistent / Wi-Fi off at boot
- https://github.com/esp8266/Arduino/blob/master/doc/ota_updates/readme.rst — OTA requirements
- https://github.com/esp8266/Arduino/blob/master/libraries/ESP8266WiFi/src/ESP8266WiFiSTA.cpp — `ETS_UART_INTR_DISABLE` around begin/connect
- https://github.com/esp8266/Arduino/issues/9343 · https://github.com/esp8266/Arduino/issues/7448 · https://github.com/esp8266/Arduino/issues/9046 · https://github.com/esp8266/Arduino/issues/8950 — open mDNS / Wi-Fi issues
- https://github.com/platformio/platform-espressif8266/releases/tag/v4.2.1 — platform release
- https://github.com/ESP32Async/ESPAsyncWebServer — v3.12.1, ESP8266 CI
- https://github.com/ESP32Async/ESPAsyncWebServer/issues/511 — ESPAsyncTCP abort use-after-free, maintainer reply
- https://github.com/ESP32Async/ESPAsyncWebServer/issues/343 · https://github.com/ESP32Async/ESPAsyncWebServer/issues/364 — ESP8266 regressions
- https://github.com/ESP32Async/ESPAsyncTCP — archived
- https://github.com/ESP32Async/AsyncTCP/pull/122 — ESP8266 port prototype (open)
- https://github.com/Links2004/arduinoWebSockets/releases/tag/2.7.2 — WebSockets 2.7.2
- https://github.com/Makuna/NeoPixelBus/wiki/ESP8266-NeoMethods — methods, pins, buffers
- https://github.com/Makuna/NeoPixelBus/wiki/FAQ-%235 — timing math
- https://github.com/Makuna/NeoPixelBus/wiki/FAQ-%237 — memory per method
- https://github.com/Makuna/NeoPixelBus/discussions/532 — Wi-Fi disables UART interrupts (AsyncUart)
- https://github.com/Makuna/NeoPixelBus/blob/master/src/internal/methods/NeoEsp8266UartMethod.h — sync vs async implementation
- https://github.com/FastLED/FastLED/blob/master/src/platforms/esp/8266/README.md — FastLED ESP8266 behaviour
- https://github.com/FastLED/FastLED/issues/4944 — UART driver re-plumb (2026-10-27)
- https://github.com/wled/WLED/blob/main/platformio.ini — field configuration on ESP-01 1 MB
- https://github.com/tzapu/WiFiManager · https://github.com/alanswx/ESPAsyncWiFiManager — provisioning libraries
- https://github.com/datacute/DoubleResetDetector · https://github.com/khoih-prog/ESP_DoubleResetDetector — reset detectors
- https://arduinojson.org/news/2024/01/03/arduinojson-7/ — v7 memory model and size
- https://isc.sans.edu/diary/33172 — captive-portal probe URLs (2026-07-21)
- https://firefox-source-docs.mozilla.org/networking/captive_portals.html — Firefox probe
- https://developer.chrome.com/docs/modern-web-guidance/guides/security/local-network-access — Chrome LNA rules
- https://developer.chrome.com/blog/local-network-access — LNA launch post (2025-06-09)
- https://www.npmjs.com/package/vite-plugin-singlefile — 2.3.4, Vite 8 peer
- https://github.com/vuejs/petite-vue — last push 2024-07, last npm publish 2022-05

Local reference: ESPurna stability check — `/home/dmitry/dev/my/proj/espurna/code/espurna/system.cpp:902`, `/home/dmitry/dev/my/proj/espurna/code/espurna/config/general.h:201`.
