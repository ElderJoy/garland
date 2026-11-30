# Device API (v1)

One page, served gzipped from flash at `/`. It talks to the device over HTTP (port 80) and a WebSocket (port 81).
Ids (effect, palette) are stable strings; indexes are never sent.

## HTTP

| Method | Path | Body / reply |
|---|---|---|
| GET | `/` | the page (gzip) |
| GET | `/api/meta` | `{"fx":[{"id":"stars","name":"Stars","ix":"Density","tags":"2tw cz xm","dix":128,"own":false}],"pal":[{"id":"rgb","name":"RGB","group":"color","c":["ff0000","00ff00",…16 samples]}],"groups":["xmas","warm","cold","color"]}` — `ix` empty = effect ignores intensity; `own` = palette ignored; `dix` = default intensity; `tags` = level, look, sparse, moods (see src/fx/effects.def) |
| GET | `/api/wifi` | `{"mode":"ap"\|"sta"\|"ap+sta","ssid":"…","hidden":false,"connected":true,"ip":"192.168.1.50","rssi":-61,"apName":"Garland-51BD"}` |
| GET | `/api/scan` | `{"busy":true}` while scanning (poll every 1 s), then `{"nets":[{"ssid":"Home","rssi":-60,"open":false}]}` — hidden networks are not listed |
| POST | `/api/wifi` | `{"ssid":"Home","pass":"…","hidden":true,"name":"Papa"}` → `{"ok":true}`; saves the name at once, then the network, then restarts 1.5 s later and joins with the hotspot off; if joining fails, the hotspot returns after 20 s with the reason |
| POST | `/api/retry` | `{}` — try the saved network now: the hotspot goes off for a 15 s trial and returns if joining fails |
| POST | `/api/reboot` | `{}` |
| GET | `/api/log` | event log as plain text: Wi-Fi, setup, settings saves, restarts; kept across restarts (`/log.txt` + `/log.1`, ~4 KB each) |
| DELETE | `/api/log` | clear the event log |
| POST | `/api/factory` | `{}` — wipes settings and Wi-Fi |

## WebSocket `ws://<host>:81/`

Server → page (JSON text frames):

- `{"t":"state", "on":true,"bri":150,"fx":"stars","pal":"rgb","speed":128,"ix":128,"shuffle":false,"glitter":false,"gd":64,"rot":0,"hold":false,"next":12000,"leds":150,"order":"GRB","limit":0,"name":"Garland","ver":"0.1.0","mA":140,"fxOn":["stars",…],"palOn":["rgb",…],"custom":[["ff0000","ffffff"],[],[],[]],"calib":0}`
  - `rot`: scene duration in ms; `0` = random 15–30 s; `-1` = never change. `next`: ms until the next change (`-1` none / on hold).
  - `pal` may be `"custom0"`..`"custom3"` (user palettes) or `"color"` with `"color":"ff8800"` (one colour).
  - `audio`: `true` while WLED Audio Sync packets arrive (one within the last second); the sound effects react only then.
  - sent on connect and whenever anything changes (≤ 5/s).
- `{"t":"peers","list":[{"id":"51bd","name":"Garland","ip":"192.168.1.50","self":true},{"id":"a2f0","name":"Tree","ip":"192.168.1.51","self":false}]}` — other garlands on the LAN; sent on connect and on change.

Page → server: one message per user action.

- `{"t":"set", …any subset of state keys…}` — e.g. `{"t":"set","bri":80}`, `{"t":"set","fx":"stars"}`, `{"t":"set","pal":"jul"}`, `{"t":"set","fxOn":["stars","run"]}`, `{"t":"set","color":"ff8800"}`, `{"t":"set","leds":150}`, `{"t":"set","name":"Tree"}`
  - `shuffle`: `true` gives every new effect (rotation, Next, Prev, a tap) a random speed (20–80 %) and intensity (20–90 %) in 10 % steps; a palette change keeps them. `speed` and `ix` in `state` show what plays now; the saved values are not changed, and `false` brings them back at once. Moving a slider while shuffled saves that value as usual.
- `{"t":"next"}` / `{"t":"prev"}` — next / previous scene
- `{"t":"test","c":"ff0000"}` — whole strip one colour through the current colour order (colour-order check); `{"t":"test"}` ends it, and it ends by itself after 2 min
- binary frame, 44 bytes — one WLED Audio Sync v2 packet (same layout as the UDP one, docs/07_ideas_sound.md §4.1). The page sends these from the phone microphone (Sound → "This phone's microphone"), about 40 per second; sound effects treat them like UDP packets
- `{"t":"calib","n":120}` — light LEDs 1..n, n-th red; `n:0` ends
- `{"t":"custom","slot":0,"c":["ff0000","ffffff"]}` — 1..16 colours; `[]` clears

Multi-garland: the page opens one WebSocket per peer IP and switches which one the controls talk to (chips at the top). All garlands accept `Access-Control-Allow-Origin: *` on `/api/meta`.
