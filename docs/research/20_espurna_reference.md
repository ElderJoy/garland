# 20 — ESPurna as reference for the garland firmware

## Summary

ESPurna (`/home/dmitry/dev/my/proj/espurna/code`) is a proven reference for every area we need. Most of it is far bigger than a garland needs.

- **Copy as-is (ideas and small code):** the Wi-Fi rules (no SDK autoconnect, no `persistent`, wait for the SDK events, scan then sort by signal strength, fall back to an access point, stop it after 60 s with no clients); the captive-DNS portal; serving the gzipped page from PROGMEM with a 304 check; the boot crash counter in RTC memory; the 4 KB key-value settings sector with deferred commit; and the OTA header check.
- **Simplify:** the build scripts and the web UI pipeline (gulp, rollup, jsdom, presets) become one gzip + header script; the websocket post-queue becomes a fixed per-client budget.
- **Skip:** shared-libdeps installer, single-source build, EEPROM rotation library, heartbeat, terminal, multi-preset UI.
- **Pinned versions:** Arduino core 2.7.4 by default (`espressif8266 @ 2.6.3`), with 3.1.2 as an option (`@ ~4.2.0`). ESPAsyncTCP `#7e9ed22` (2018) and ESPAsyncWebServer `#b0c6144` (2019). Neither library is vendored in git; a pre-build script installs them.
- **Traps we must design around:**
  - Saving the garland brightness on every slider move writes flash each time (`garland.cpp:247`).
  - `MDNS.queryService` blocks for up to 1 s (`mdns.cpp:85-87`).
  - The 1 MB layout has no filesystem, and an OTA image must fit in half of the free flash.
  - Unknown-host requests must be closed at once, or the heap runs out (issue #1660).

---

Certainty words: **certain** = read in code at the cited line. **likely** = inferred from code plus well-known ESP8266 behaviour, not stated in ESPurna. **medium** = reasoned, not verified.
All paths are relative to `/home/dmitry/dev/my/proj/espurna/code/` unless absolute.

## 1. Project layout and build

### How ESPurna does it

| Item | Evidence | What it does |
|---|---|---|
| Source dir | `platformio.ini:2-4` | `src_dir = espurna`, plus the extra configs `platformio_ota.ini` and `platformio_override.ini` for local changes. |
| Core pin | `platformio.ini:36-43` | `platform = espressif8266 @ 2.6.3` (= Arduino core **2.7.4**). `platform_latest = espressif8266 @ ~4.2.0` (= core **3.1.2**). Older cores are marked "not supported". |
| Flash layouts | `platformio.ini:53-68` | `board_1m = esp01_1m`, `ldscript_1m = eagle.flash.1m.ld`: "999 KB sketch, 4 KB eeprom, 16 KB reserved", **no filesystem**. Comment at `:47-51`: the board and ldscript must match the real flash size, or OTA breaks. |
| Env bases | `platformio.ini:204-260` | `[env:esp8266-1m-base]` and the others set board + ldscript. `-latest-base` envs use core 3.1.2 and `-git-base` envs use core master. Device envs `extends = env:esp8266-1m-base` and add only `build_src_flags = -D...`. |
| Global flags | `platformio.ini:94`, `:184` | `-g -w -DNO_GLOBAL_EEPROM -DPIO_FRAMEWORK_ARDUINO_LWIP2_HIGHER_BANDWIDTH`. `board_build.flash_mode = dout` (safe for ESP-01S). |
| Debug flags | `platformio.ini:97-124` | `DEBUG_ESP_*`, plus a hint for `DEBUG_ESP_OOM` / `UMM_POISON_CHECK` / `DEBUG_ESP_HWDT`. These must go in global `build_flags`, not `build_src_flags`. |
| Libraries | `platformio.ini:126-166` | `shared_lib_deps` installed into `libraries/` (shared by all envs), not `lib_deps`. Reason: PlatformIO 6 installs per env (`:133-136`). `lib_ignore = AsyncTCP, Brzo I2C` (`:189-191`). |
| Garland env (local, uncommitted) | `platformio.ini:1080-1082` (git diff) | `[env:garland-esp01s] extends esp8266-1m-base`, `-DGARLAND_SUPPORT=1 -DGARLAND_DATA_PIN=2`. |

**`scripts/pio_pre.py`** (runs before the platform loads):
- Reads OTA/build-name env vars (`:33-47`).
- `ESPURNA_IP` set → switches upload to `espota` with `--auth` (`:129-140`).
- Installs and prunes the shared libs (`:74-110`, `:153-155`).
- Ignores `espurna.ino` (`:160-166`).
- Single-source build option (`:169-170`).
- re2c targets (`:173`).

**`scripts/pio_main.py`** (runs after the platform loads):
- Writes a linker `.map` (`:39-41`).
- Turns warnings back on for project code only (`:44`).
- Drops `printf`/`scanf` float support to save flash (`:48` → `espurna_utils/hooks.py:19-25`).
- Adds `dist/ld` to the linker path (`:49`).
- OTA binary-size check (`:52-56` → `espurna_utils/checks.py:105-129`): warns when the block-aligned `.bin` is at least half of (flash − 16 KB).
- Version injection (`:66`), `build-and-copy` target (`:73`), gzip builder (`:76`), patches for elf2bin and cachedir (`:94-101`).

**Web UI pipeline:**
- Tools: `package.json` lists gulp 5, rollup 4, esbuild, html-minifier-terser, jsdom and vite 6. Vite is for the dev server only.
- `gulpfile.mjs` steps: inline every `<inline-source>` into `html/index.html` → minify → compress (gzip or brotli) → write `espurna/static/index.<preset>.html.ipp`.
- The output holds three PROGMEM arrays (`gulpfile.mjs:417-446`): `webui_last_modified`, `webui_content_encoding` and `webui_data[]`.
- The gzip header is normalised (`gulpfile.mjs:299-327`): mtime = 0 and OS byte = 0xff, so builds are reproducible.
- Presets select a UI per device (`config/webui.h:7-16`, `html/preset/`).
- Measured size: the garland image is **29,922 bytes** gzipped. Method: counted `0x` tokens in `espurna/static/index.garland.html.ipp` (certain).

### Traps and lessons
- **OTA needs the image to fit in half of the free flash.** On 1 MB this is about 500 KB, unless the `.bin` is gzip-compressed (`checks.py:120-129`; `ota.cpp:53-57` accepts the gzip magic `1F 8B`) (certain). A compressed OTA needs core ≥ 2.7 eboot (likely — ref esp8266/Arduino#6820, cited at `ota.cpp:53`).
- **The stock `eagle.flash.1m.ld` has no FS.** We want LittleFS, so we need `eagle.flash.1m64.ld` (64 KB FS) or `1m128`. Either shrinks the OTA space (likely; layout per the core's ld files, not checked here).
- Float printf is removed. As a side effect, `%f` prints garbage (`pio_main.py:46-48`) (certain).

### Recommendation for the garland firmware
- **Copy:** the `[common]` / `[env:*-base]` / `extends` structure; `flash_mode = dout`; `-DPIO_FRAMEWORK_ARDUINO_LWIP2_LOW_MEMORY` or `HIGHER_BANDWIDTH`; one `platformio_override.ini` for local flags.
- **Copy:** pin exact library commits by git hash, as ESPurna does.
- **Simplify:**
  - Use plain `lib_deps` — one env makes the shared-libs installer pointless.
  - Replace gulp, rollup and jsdom with one ~60-line `scripts/build_web.py`. It inlines CSS/JS, minifies (optional), runs `gzip -9n` with mtime 0, and emits `src/web/index_html.h` with `PROGMEM` data, `Last-Modified` and length.
  - Hook it as `extra_scripts = pre:scripts/build_web.py`, so the header is rebuilt when `web/` changes.
- **Copy:** a post-build size check that fails the build when the `.bin` is too big for OTA.
- **Skip:** single-source build, re2c, cachedir patch, presets, the elf2bin patch (core 3.1.2 does not need it — medium).
- **Core choice:**
  - Start on **3.1.2** (`espressif8266 @ 4.2.0`). It has LittleFS and an `MDNS.begin` that runs once, and ESPurna already ships `-latest-base` envs for it (`platformio.ini:220-239`).
  - Keep `@ 2.6.3` (core 2.7.4) as a fallback env.
  - Certainty: medium. ESPurna's default is still 2.7.4.

## 2. Wi-Fi (`espurna/wifi.cpp`, 3139 lines)

### How ESPurna does it
- **Single state machine in `loop()`** (`wifi.cpp:2808-2979`):
  - States: `Boot → Idle`; `Init` (prepare networks) → `WaitScan` → `Connect` → `WaitConnected` → `Connected` / `Timeout` → `Fallback`.
  - External requests go into an `Action` queue, one action per loop, only in `Idle` (`:371-400`, `:2685-2797`). Nothing touches Wi-Fi from callbacks.
- **SDK auto-behaviour turned off:**
  - `WiFi.persistent(false)` (`:2990`) stops the SDK writing credentials to flash on each begin.
  - SDK reconnect policy and auto-connect are off (`:1365-1371`).
  - Credentials go through `wifi_station_set_config_current` (RAM only) (`:1512`).
- **Events, not polling:**
  - `WiFi.onStationModeDisconnected` and `onStationModeGotIP` only set two flags (`:1699-1716`).
  - Handlers are held as `static` objects. If the handler object is destroyed, it unregisters (`:1700`).
  - Comment `:1634-1655`: `wifi_station_get_connect_status()` can stay CONNECTING forever, and `WiFi.isConnected()` misses a silent AP drop. So it relies on the SDK events (certain).
- **Connect details:**
  - Calls `disconnect()` and then `yield()` before each attempt, to cancel stale SDK tasks and absorb the spurious DISCONNECTED event (`:1431-1439`).
  - Checks SSID ≤ 32 and passphrase 8..64 before calling the SDK (`:1471-1498`).
  - When the scan gave a BSSID and channel, it pins them (`:1502-1519`).
- **Multiple networks:**
  - Up to 5 networks (`config/general.h:560-561`).
  - Scan first (`WIFI_SCAN_NETWORKS 1`, `general.h:614-615`), sort by RSSI, keep only configured SSIDs whose auth type matches (`wifi.cpp:1850-1889`).
  - Each network gets 3 retries at 3 s intervals (`general.h:548-553`, `wifi.cpp:1417-1427`).
- **Fallback timing:**
  - All networks fail (about 9 s per network) → `State::Fallback`.
  - The AP starts if `apMode = fallback`, and a new full cycle is scheduled every **120 s** (`WIFI_RECONNECT_INTERVAL`, `general.h:556-557`; `wifi.cpp:2862-2869`).
  - Once the station connects, a repeating **60 s** timer (`WIFI_FALLBACK_TIMEOUT`, `general.h:585-586`) stops the AP when it has 0 clients (`wifi.cpp:2177-2193`). A websocket disconnect also triggers that check (`ws.cpp:1034`).
- **Lost link:** reconnect after `RecoveryInterval = 3 × 3 s = 9 s` (`wifi.cpp:843`, `:2958-2964`).
- **Captive portal:**
  - `DNSServer` answers `*` with the AP IP and reply code `NoError` (`wifi.cpp:2111-2118`).
  - `dns.processNextRequest()` runs every loop while the AP is up (`:2966-2971`).
  - The AP allows max 4 clients, is not hidden, uses channel 1 (`:1930-1936`, `general.h:600-601`).
  - An invalid user SSID or passphrase falls back to the defaults or an open AP (`:2042-2054`).
- **Opmode guard:** `ensure_opmode` waits up to 1 s for the mode change and calls `abort()` if it never lands (`:330-357`).
- **Unstable boot → AP only:** the boot action checks `systemCheck()` and starts only the AP (`:2784-2788`).
- **Other settings:**
  - Gratuitous ARP every 15-30 s while connected, for routers that drop idle ARP entries (`general.h:638-648`, `wifi.cpp:2972-2977`, ref PR #1877).
  - Sleep is `WIFI_SLEEP_MODE_NONE` (`general.h:604-605`).
  - TX power is 20 dBm, with a note that issue #6366 was "high tx power causing weird behavior" (`general.h:654-656`).
- **Core 3.x note:** Wi-Fi is asleep at boot and wakes on the first `WiFi.mode`/`begin`/`softAP` call (`wifi.cpp:2981-2987`).

### Traps and lessons
- **SDK auto-connect plus its own state machine fight each other**, and `persistent(true)` writes flash on every begin. Turn both off (certain — `:1351-1371`, `:2990`).
- **Never trust `WiFi.status()` for link loss.** Use the DISCONNECTED and GOT_IP events (certain — `:1641-1655`).
- **One radio, one channel (likely).** While the AP is up, each STA scan or connect attempt (every 120 s) can move the radio channel and drop the phone that is in the portal. ESPurna does not guard against this.
- **The AP must not linger after setup.** ESPurna turns it off only when it has 0 clients, so a phone left on the AP keeps it alive (certain — `:2185-2192`).

### Recommendation for the garland firmware
- **Copy (simplified, ~300 lines instead of 3100):** the same states — Idle / Scan / Connect / WaitEvent / Connected / Fallback. Keep the action queue, persistent(false), SDK autoconnect off, event flags, disconnect+yield before connect, and the length checks.
- **Networks:** 1–2 saved networks, scan + RSSI sort, 3 × 3 s retries.
- **Timers:** keep 120 s full-cycle retry and 60 s "AP has no clients → stop AP".
- **Add:** pause STA retries and scans while `WiFi.softAPgetStationNum() > 0`, so the setup phone is not kicked (medium).
- **Add:** after the portal saves credentials, try STA once. On GOT_IP, show the new IP or `garland-xxxx.local` on the portal page before the AP shuts down.
- **Copy:** captive DNS `*` and `processNextRequest()` every loop; `WIFI_SLEEP_MODE_NONE` (steady latency for animation sync).
- **Skip:** periodic "better network" scan, static IP per network, GARP (add only if routers lose the device), terminal commands.

## 3. Web server and websocket (`web.cpp`, `ws.cpp`)

### How ESPurna does it
- **Server setup:** one heap-allocated `AsyncWebServer` (`web.cpp:774-775`), with `rewrite("/", "/index.html")` (`:785`).
- **Page:** `_onHome` (`:586-622`):
  - Returns 304 if `If-Modified-Since == webui_last_modified`.
  - Otherwise `beginResponse_P(200, "text/html", webui_data, size)` with `Content-Encoding: gzip` and `Last-Modified` (`:150-162`).
  - Adds security headers `X-XSS-Protection`, `nosniff` and `X-Frame-Options: deny` (`:138-148`).
  - With TLS on, the page is sent in chunks sized to heap/3 (`:599-613`).
- **AP-mode host filter:**
  - `_isAPModeRequest` accepts a request on the AP interface only when `Host` is the AP IP or `<hostname>.` (`:344-369`).
  - Anything else gets **404 and an immediate `client()->close()`**, because "the connection will linger" and exhaust memory (issue #1660) (`:372-387`, `:676-694`, `:696-710`).
- **Captive endpoints:** `/generate_204` and `/fwlink` → 302 to `http://<ap-ip>` with `Connection: close` (`:562-581`, `:807-810`).
- **Discovery endpoint:** `/discover` returns JSON with the hostname etc. (`:403-431`).
- **Settings backup:** `/config` GET/POST (`:803-804`).
- **Auth:**
  - HTTP Basic, `admin` + device password (`web.cpp:335-341`).
  - The websocket uses a ticket. `GET /auth` with Basic auth stores an IP ticket for 1800 s in a 5-slot table, and returns 429 when the table is full (`ws.cpp:709-740`).
  - On connect, a client without a valid ticket is closed (`ws.cpp:1008-1015`). Dev envs set `-DNOWSAUTH` (`platformio.ini:301-321`).
  - The default password forces a "change password" UI (`ws.cpp:985-996`).
- **Inbound websocket messages:**
  - Per-client `WebSocketIncomingBuffer` reassembles fragments, **max 4096 bytes**, and drops anything bigger (`libs/WebSocketIncomingBuffer.h:12`, `:39-56`).
  - JSON is parsed with `DynamicJsonBuffer(512)` (ArduinoJson 5) (`ws.cpp:864`).
- **Outbound websocket messages:**
  - Built lazily from a `std::queue` of callbacks, **one message per `loop()`** (`ws.cpp:1059-1129`).
  - It waits while `client->queueIsFull()` and drops entries older than 10 s (`:1074-1098`).
  - The library caps each client's queue at `WS_MAX_QUEUED_MESSAGES 8` (`libraries/ESP Async WebServer/src/AsyncWebSocket.h:30`).
  - A status push goes out every 30 s (`general.h:725-726`).
- **No client-count cap.** `WS_MAX_CLIENTS 5` only sizes the ticket table (`ws.cpp:709-712`), and there is no `cleanupClients()` call anywhere in `ws.cpp` (certain — grep).
- **OTA and websocket:** progress is not sent over the websocket during OTA, to avoid ping-back problems (#1574) (`ota.cpp:73-78`).

### Traps and lessons
- **Close unknown requests at once**, or ESPAsyncTCP keeps the PCB and its buffers (certain — `web.cpp:378-381`).
- **Never send from async callbacks.** Queue the work and send from `loop()`, checking `queueIsFull()`/`canSend()` first (certain — `ws.cpp:1094-1098`).
- **The old ESPAsyncWebServer `b0c6144` leaks.** `ota_web.cpp:77-81` says a remote close or early body "will leak 1460 bytes" (upstream PR #660) (certain).

### Recommendation for the garland firmware
- **Copy:** the gzip PROGMEM page with `Last-Modified`/304, the security headers, `Connection: close`, and 404+close for unknown paths.
- **Captive portal:** 302-redirect every unknown host or path while in AP mode to `http://192.168.4.1/`, not 404. That covers the Android `/generate_204`, iOS `/hotspot-detect.html` and Windows `/connecttest.txt` checks (medium — ESPurna sends 404+close for foreign hosts, so iOS behaviour is not proven there).
- **Simplify websocket output:** a fixed per-client budget. Send only when `client->canSend()`. Coalesce state into one "latest state" JSON instead of a callback queue. Cap clients at 3–4 with `ws.cleanupClients(4)` every second (medium — ESPurna does not do this).
- **Simplify websocket input:** keep a hard max message size (1–2 KB is enough for the garland) and a static `StaticJsonDocument<512>` (ArduinoJson 6) per parse.
- **Auth:** Basic auth on `/` only when a password is set. Skip the ticket table on a home LAN, or keep the simple IP-ticket idea if a password is required.
- **Peer discovery over HTTP:** copy the `/discover`-style JSON endpoint (`/api/info`: name, version, MAC, IP, LED count).
- **Libraries:** do not pin 2018/2019 commits. Use the maintained forks for ESP8266 (`esphome/ESPAsyncWebServer-esphome` + `esphome/ESPAsyncTCP-esphome`, or `mathieucarbou/ESPAsyncWebServer` + `ESPAsyncTCP` builds) at an exact version (medium — not checked here; check before choosing).

## 4. Settings (`settings.cpp`, `storage_eeprom.cpp`, `settings_embedis.h`)

### How ESPurna does it
- **Storage:**
  - A key-value store in one **4 KB flash sector** (`EepromSize = SPI_FLASH_SEC_SIZE`, `storage_eeprom.h:108`), mirrored in RAM by the `EEPROM_Rotate` lib.
  - Header: 11 + 3 reserved bytes (`storage_eeprom.h:97-104`).
  - Crash data uses the bytes up to 256 (`crash.cpp:63-66`).
  - Key-values are written right to left as `<value><len16><key><len16>` (`settings_embedis.h:29-32`, `:557`; `settings.cpp:30-44`).
- **Integrity:** CRC plus a sector counter. A bad CRC → fill with 0xFF and commit defaults (`storage_eeprom.cpp:72-78`, `:90-95`).
- **Wear:** rotation across a pool of sectors, **2 on 1 MB** (`storage_eeprom.cpp:46-66`). Rotation is turned off during OTA so nothing writes the EEPROM area mid-update (`ota_web.cpp:104-105`, `ota_arduinoota.cpp:40-43`).
- **Commit strategy:**
  - Each key-value write calls `commit()` → `setDirty()` + `autosaveSettings()` → `eepromCommit()`. That only **sets a flag** (`settings.h:83-86`, `settings.cpp:678-682`, `storage_eeprom.cpp:160-162`).
  - `eepromLoop()` does the real flash write once on the next loop (`storage_eeprom.cpp:260-265`), so many `setSetting` calls in one handler cost one sector write.
  - `SETTINGS_AUTOSAVE 1` by default (`general.h:1149-1150`).
- **Backup:** `/config` export and import as JSON (`settings.cpp:692-700`).

### Traps and lessons
- **Coalescing per loop is not debouncing.** The ESPurna garland module calls `setSetting` on every brightness or speed action (`garland.cpp:247`, `:255`). A dragged slider means one 4 KB erase+write per websocket message (certain — code path above; wear impact likely).
- The RAM mirror costs 4 KB of heap for the whole runtime (likely — EEPROM emulation keeps a sector-sized buffer).

### Recommendation for the garland firmware
- **Simplify:** LittleFS with one `/cfg.json` (ArduinoJson 6, schema version field). Write to `/cfg.tmp`, then `rename` (atomic on LittleFS). LittleFS wear-levels by itself, so skip EEPROM_Rotate.
- **Copy the deferred-commit idea, with a debounce added:** `markDirty()` sets a timestamp. `loop()` saves when dirty and 5 s have passed since the last change, and also before an OTA or reboot.
- **Split the data:** live animation state (brightness, speed, current effect) is saved debounced. Wi-Fi credentials are saved immediately.
- **Alternative if LittleFS does not fit 1 MB + OTA:** copy ESPurna's approach — one raw 4 KB sector, JSON or key-value, CRC, written only on debounce (medium).
- **Skip:** the embedis key-value engine, rotation library, terminal commands.

## 5. mDNS, OTA, system loop, crash recording, safe mode

### mDNS (`mdns.cpp`)
- **What ESPurna does:**
  - Core 2.7.x needs `MDNS.begin()` after the STA is up, so it starts on `StationConnected`. Core 3.x calls `begin()` once in setup. Calling mDNS methods before `begin()` "is prone to crashing" (`mdns.cpp:114-132`) (certain).
  - `MDNS.update()` runs in loop (`:73-75`).
  - It advertises `_http._tcp` and the ArduinoOTA `_arduino._tcp` TXT records (`:29-66`).
- **Trap:** `MDNS.queryService()` **blocks ~1000 ms** by default (`mdns.cpp:85-87`), and that freezes the animation (certain).
- **Recommendation for peer discovery (medium):**
  - **Copy:** `begin` once (core 3.x) plus `update()` in loop; advertise `_garland._tcp` with TXT records `name`, `ver`, `leds`, `id`.
  - **Avoid** the blocking query. Use either the async service-query API of the LEAmDNS responder in core 3.x (check it exists), or a **UDP broadcast beacon** (for example every 5 s on a fixed port, JSON ≤ 200 B) for peer discovery.
  - The UDP beacon is simpler and does not block.

### OTA (`ota.cpp`, `ota_web.cpp`, `ota_arduinoota.cpp`)
- **Web upload:** `POST /upgrade` (`ota_web.cpp:145-150`):
  - Auth first.
  - On the first chunk: reject if an update is already running, if the chunk is empty, or if `otaVerifyHeader` fails. That check needs magic `0xE9` or gzip `1F 8B`, and a flash-size field ≤ the real chip size (`ota.cpp:48-71`).
  - `Update.runAsync(true)`, then `Update.begin((freeSketchSpace − 0x1000) & 0xFFFFF000)` (`ota_web.cpp:108-115`).
  - Each write is length-checked. On final: `Update.end(true)`, then a deferred reset with reason `Ota` (`ota.cpp:29-40`, `system.cpp:1563-1571`).
- **ArduinoOTA:** port 8266 with a password (`ota_arduinoota.cpp:27-33`). It is synchronous and blocking, so it backs up EEPROM before it starts (`:39-43`).
- **Two-step minimal image:** `espurna-minimal-*-1m` envs (`platformio.ini:262-292`) exist for images too large to OTA.
- **Recommendation:**
  - **Copy:** the web upload handler almost verbatim — header check, `runAsync`, deferred reboot, and no websocket progress spam.
  - **Optional:** ArduinoOTA as a dev-only flag.
  - **Required:** keep the firmware under the OTA half-size, or ship gzip `.bin` files.

### System loop, heap, watchdog (`main.cpp`, `system.cpp`)
- **Loop:**
  - Registered loop callbacks run in order, then once-callbacks, then `delay(loop_delay)` (`main.cpp:129-156`).
  - Default is 10 ms, clamped to 10–300 ms. The comment says "some SYS tasks require more time than yield()" (`main.cpp:40-49`, `general.h:23-24`) (certain).
- **Heap:** `system_get_free_heap_size()`, the initial heap is recorded, and `getHeapStats` gives fragmentation (`system.cpp:805-830`). Free heap goes out in the websocket status every 30 s (`ws.cpp:536-537`).
- **Reset:** a deferred reset via a timer and a pending flag, with a custom reason kept in RTC memory (`system.cpp:1548-1571`, `:994-996`).
- **Boot sanity (`boot::pre`):**
  - Erases the SDK Wi-Fi config sector if it is corrupt (`system.cpp:1132-1165`).
  - Handles a Tasmota-OTA leftover (`:1105-1127`).
- **Watchdog:** no explicit `ESP.wdtFeed`. It relies on returning from `loop()` plus the delay (certain — none in `main.cpp`).
- **Recommendation:**
  - **Copy:** a cooperative loop with no blocking calls. Run the animation tick by `millis()` (frame budget about 16–20 ms). Call `delay(1)`, or yield, every loop. A fixed 10 ms delay would cap animation at about 60–80 fps, which is fine.
  - **Copy:** free heap, max block and fragmentation in the `/api/info` status. Reboot through a deferred flag. Store the reason in RTC memory.
  - **Skip:** the heartbeat framework (`system.cpp:1233-1490`).

### Crash recording (`crash.cpp`)
- **What ESPurna does:**
  - `custom_crash_callback` writes the reset reason, exception cause, epc1-3, excvaddr, depc and up to about 220 bytes of stack into the settings sector, then force-commits (`crash.cpp:288-354`).
  - It skips the write when EEPROM is not ready, when the stability counter is above 1 (repeat crash), or during a planned reset (`:291-306`).
  - The dump is printed once and then the timestamp is cleared (`:129-132`).
- **Recommendation:**
  - **Simplify:** in `custom_crash_callback`, store only the `rst_info` fields + 16 stack words in **RTC user memory**, not flash (medium).
  - Show them in `/api/info` and the web UI.
  - Writing flash inside the crash handler works for ESPurna, but RTC is safer and costs no wear.

### Stability counter / safe mode (`system.cpp:998-1097`, `main.cpp:216-224`)
- **How the counter works:**
  - A counter in RTC memory, guarded by a magic value (`rtcmem.cpp:44`, `:61`).
  - Power-on or external reset → set to 1. Any other reset → +1 and a 60 s timer that sets it back to 1 (`SYSTEM_CHECK_TIME 60`, `SYSTEM_CHECK_MAX 3`; `general.h:197-206`).
- **At 3 or more → unstable mode:**
  - `setup()` stops right after Wi-Fi, OTA and telnet. No web server or features start (`main.cpp:202-224`).
  - Wi-Fi starts only the AP (`wifi.cpp:2784-2788`).
- **Recommendation: copy.** About 40 lines.
  - In safe mode, start the AP, the minimal web page and OTA upload, and **do not start the LED driver or the effects**. A bad effect or a corrupt config is the most likely boot loop.
  - Also clear the config after N=5 crashes (medium).

## 6. Pinned versions and vendoring

| Component | Exact pin | Where |
|---|---|---|
| PlatformIO platform (default) | `espressif8266 @ 2.6.3` → Arduino core **2.7.4** | `platformio.ini:36`, `:42` |
| PlatformIO platform (latest) | `espressif8266 @ ~4.2.0` → Arduino core **3.1.2** | `platformio.ini:39`, `:43` |
| Toolchain for git builds | `platformio/toolchain-xtensa@^2.100300.220621` | `platformio.ini:172` |
| ESPAsyncTCP | `https://github.com/me-no-dev/ESPAsyncTCP.git#7e9ed22` (commit 2018-07-24, `library.json` version 1.2.0) | `platformio.ini:141`; `git -C libraries/ESPAsyncTCP log -1` |
| ESPAsyncWebServer | `https://github.com/me-no-dev/ESPAsyncWebServer#b0c6144` (commit 2019-06-24, version 1.2.2) | `platformio.ini:145`; `git log -1` in `libraries/ESP Async WebServer` |
| ArduinoJson | `bblanchon/ArduinoJson@^5.13.4` (v5 API) | `platformio.ini:142` |
| EEPROM_Rotate | `xoseperez/EEPROM_Rotate@^0.9.2` | `platformio.ini:144` |
| Adafruit NeoPixel | `adafruit/Adafruit NeoPixel@^1.7.0` (used by `garland.cpp:50`, `:156`) | `platformio.ini:166` |

- **Vendored?** No (certain). Only `code/libraries/README` is tracked (`git ls-files code/libraries`). The folders under `libraries/` are git clones that `pio_pre.py:153-155` installs at build time.
- **Recommendation:** pin exact versions or commit hashes in `lib_deps`, and commit `platformio.ini` only. Vendoring is not needed.
- **LED driver:** do not copy ESPurna's Adafruit NeoPixel choice for GPIO2. On ESP8266 it bit-bangs with interrupts off during `show()`. GPIO2 is UART1 TX, so `NeoPixelBus` with `NeoEsp8266Uart1Ws2812xMethod` drives WS2812 from hardware without blocking Wi-Fi (likely — NeoPixelBus docs, not ESPurna evidence).

## Copy / simplify / skip at a glance

| Area | Copy | Simplify | Skip |
|---|---|---|---|
| Build | env base + extends, dout, exact pins, size check | web build → one gzip+header script; plain `lib_deps` | shared-lib installer, single-source, re2c, presets |
| Wi-Fi | event-driven state machine, persistent(false), SDK autoconnect off, scan+RSSI, 3×3 s / 120 s / 60 s timers, captive DNS | 1–2 networks; pause retries while the AP has clients | better-network scan, GARP, static IP |
| Web/websocket | gzip PROGMEM + 304, security headers, 404+close, 302 captive, `/discover` | latest-state websocket push with `canSend()`, client cap, 1–2 KB in-cap | ticket auth (unless a password is set), callback queue |
| Settings | deferred commit outside the handler | LittleFS JSON + tmp/rename + 5 s debounce | embedis key-value store, EEPROM_Rotate |
| System | RTC stability counter → safe mode, deferred reset with reason, heap in status | crash info in RTC, not flash | heartbeat, terminal, Tasmota hooks |
| mDNS/OTA | `begin` once + `update()`; web `/upgrade` handler with header check | UDP beacon for peers | blocking `queryService`, two-step minimal images |
