# ESP32 Usage Monitor — AGENTS.md

Waveshare ESP32-S3 AMOLED desk device: shows OpenCode spend/limits, weather,
trend and a clock, and mirrors agent state from an OpenCode plugin over HTTP.
Firmware is PlatformIO/Arduino, ~6.5k lines of hand-written C++ (plus generated
fonts). Host unit tests run on `native`.

## Build (PlatformIO)

```bash
pio run -e esp32-usage-monitor                              # compile
pio run -e esp32-usage-monitor -t upload                    # upload firmware
pio run -e esp32-usage-monitor -t uploadfs                  # upload filesystem
pio run -e esp32-usage-monitor -t upload -t uploadfs        # both
pio run -e esp32-ota -t upload --upload-port <IP>           # firmware, over WiFi
pio test -e native                                          # host unit tests
```

`[env:esp32-ota]` is the same firmware with `upload_protocol = espota`; the
default env stays on USB deliberately. OTA needs the firmware that contains
`src/ota.*` flashed over USB once, after which only the *app* moves — LittleFS
(config + rotated tokens) is untouched, so no `authorize.py` is needed for an
OTA (unlike `uploadfs`). `-t uploadfs` cannot go over the air, and there is no
automatic rollback. The endpoint is password-only (`ota_password`, ≥ 12 chars —
empty/short disables it); `tools/ota.sh [ip]` reads the secret from
`data/config.json`, retries, and `--gen-password` rotates it.

**A black panel right after a USB upload is not a crash and must not be
"fixed" with another flash.** esptool's post-upload `--after hard_reset` does not
always take on this board, so the chip is left parked in ROM download mode: the
USB port still enumerates but is silent, BLE does not advertise, nothing answers,
and the panel was never initialised. Reset into run mode with
`tools/serial_capture.py <port> 20 --reset-run` (or, on the 2.16 which has no
RESET key, hold `PWR` 10 s to cut the rails at the AXP and tap it once) and read
the boot log from there; `--jtag-reset` is the flag that *causes* this state. README
has the same note under "Black panel right after a USB upload".

**Hand-flashing: never pass `--flash_mode`/`-freq`/`-size` to `write_flash`.** It
rewrites each image's header, and `bootloader.bin` is built `DIO` while
`firmware.bin` is `QIO`, so `--flash_mode qio` patches the *bootloader* to QIO:
the chip then resets every ~2.5 s with `rst:0x7 (TG0WDT_SYS_RST)`, printing the
ROM banner and nothing else — which reads exactly like a firmware crash. Let
esptool `keep` the headers and `verify_flash` afterwards; README's
"Hand-flashing with `esptool`" has the exact commands.

Custom platform (not the default Espressif one): `platform` URL in
`platformio.ini`. Lib versions are pinned exactly so CI and local builds resolve
the same code; bump deliberately.

## Board support

Multiple Waveshare AMOLED boards via `-DBOARD_*` flags in `build_flags`.
Pin dispatch: `src/hw/pins.h` → `src/boards/board_*.h`.
Current: `BOARD_WAVESHARE_ESP32S3_TOUCH_AMOLED_2_16`.

## Local config (gitignored)

`data/config.json` contains auth secrets — **never committed**.
Copy from `data/config.json.example`, then authorise:

```bash
python3 tools/authorize.py          # OAuth device flow, writes refresh_token + org_id
python3 tools/authorize.py --check  # refresh + print current usage (sanity check)
pio run -e esp32-usage-monitor -t uploadfs
```

`workspace_id` (the `wrk_...` org id) is the only required base field. After
editing config, re-run `uploadfs` — except for chime, its volume, brightness, the location
(place/coords/tz/air station): those are also settable at runtime over the
settings channel or, for the four everyday controls, the on-device Settings page.
Neither path needs `uploadfs` (docs/pc-bridge.md, docs/ui-navigation.md).

> **⚠️ Token lifecycle.** The refresh token is single-use and *rotates* on every
> refresh; reusing an old one revokes the whole token family (then you must
> re-authorise). The device takes ownership after first boot and persists rotated
> tokens to LittleFS `/tokens.json`.
>
> - `pio run -t upload` (firmware only) is **safe** — it does not touch the filesystem.
> - `pio run -t uploadfs` **erases** LittleFS including `/tokens.json`, so the device
>   falls back to the (now stale) token in `config.json`. **Always run
>   `python3 tools/authorize.py` immediately before an `uploadfs`.** The second
>   `uploadfs` of an unchanged `config.json` is the fatal one, so the target now
>   refuses to run once the token it already pushed is the one still in the file
>   (`tools/uploadfs_guard.py`, state in `.uploadfs-state.json`); the escape hatch
>   is `ESP32_ALLOW_STALE_TOKEN=1`.
> - Never run `authorize.py --check` while the device is live — it rotates the token
>   and invalidates the device's copy.

The macOS arm64 `mklittlefs` workaround (the PlatformIO package ships an
x86_64-only binary and needs an arm64 replacement) is in the README,
"[macOS arm64 note](README.md#macos-arm64-note)".

## Architecture

| Path | Role — touch it when… |
|---|---|
| `src/main.cpp` | Entrypoint: `setup()`/`loop()` wiring, `uiFrame` render gate + idle/dim, the agent modal/ambient decision and card selection, power-off, chime dispatch, WiFi/mDNS bring-up. **Tunables live at the top.** |
| `src/poller.{h,cpp}` | Poll schedule + exponential backoff + wedge ladder + AP re-selection trigger. **Pure & host-tested** — change here, not in `main.cpp`, for anything about *when/what* to fetch. |
| `src/data_types.h` | Shared PODs (`UsageData`, `UsageWeek`, `WeatherData`, `MoonData`, `AirData`, `HealthData`, `SettingsView`) + `FetchJob`. Add a payload field here. |
| `src/ui_model.h` | Neutral UI enums (`UiPage`, `UiWeatherCard`) + `UiEnv`. Add a page/card here. |
| `src/ui_compose.{h,cpp}` | Picks page/card(s) for the pager state incl. the two-tile swipe transition. |
| `src/pager.{h,cpp}` | Two-axis gesture + snap/animation state machine. Touch/drag behaviour, including the agent card stack's axis (`pagerSetAgentMode`). |
| `src/usage_display.h` | Public UI drawing API (frame setup, page/card renderers, dots). |
| `src/ui/` | Drawing impl: `cards`, `trend`, `settings`, `health`, `primitives` (fonts + text helpers), `icons`, `lvgl_text`, shared palette `theme.h`. |
| `src/usage_history.{h,cpp}` | Ring of rolling spend samples feeding the Trend page's 5H view. |
| `src/trend_store.{h,cpp}` | Persists that ring to `/trend.txt` and rebases it onto the boot timeline (`trendNowSec()`), so an OTA/power cycle does not blank the 5H view. Loop task only (LittleFS). |
| `src/usage_day.{h,cpp}` | Seven local-day spend aggregates for the Trend page's 7D view. **Pure & host-tested**; weekly-meter deltas, resets, gaps and day pruning live here. |
| `src/usage_day_store.{h,cpp}` | Persists those aggregates to `/usage-day.txt` with an atomic temp-file rename. Loop task only (LittleFS). |
| `src/fetch_task.{h,cpp}` | Background FreeRTOS worker: job/result queues, token hand-off. Threading rules in the header. |
| `src/status_channel.{h,cpp}` | The transport-neutral device channel: HMAC auth, the agent session table + state machine, notices, settings validation/dispatch and the WiFi credentials request. Both transports call `statusChannelHandle()`; `statusChannelTick()` expires the notice and silent sessions. **Add a request kind here, once.** |
| `src/status_server.{h,cpp}` | The HTTP transport for that channel: port 80, a bounded request-head read, then the query + `X-Ts`/`X-Sig` pair handed to `statusChannelHandle()`. |
| `src/ble_status.{h,cpp}` | The same channel over a BLE GATT service — the fallback for a host the LAN cannot reach… and the *only* transport that exists on a device with no WiFi credentials yet. Deliberately unpaired. |
| `src/api_client.{h,cpp}` | opencode console REST client (usage + token refresh). |
| `src/weather_client.{h,cpp}` | Weather (wttr.in), three-day forecast (Open-Meteo), moon (MET Norway), air (waqi) transport. Location comes from `weatherSetLocation()`. |
| `src/http_client.{h,cpp}` | Shared **blocking** HTTPS helper: DNS/handshake/read deadlines, CA-bundle verification. |
| `src/parse/` | Header-only, host-testable payload parsers (usage/wttr/forecast/moon/air/settings) and the requests the PC sends (`wifi_cred_parse.h`, `agent_parse.h`, `notice_parse.h`), the agent session table (`agent_sessions.h`), plus the transport framings (`http_request.h`, `ble_frame.h`) and the agent state machine (`status_machine.h`). Pure functions — test them here. |
| `src/util/` | Dependency-free helpers (time/value/interval/trend/loc/url/health, the thresholds in `usage_alert.h`, the pace math in `usage_pace.h`, and `config_limits.h` — the range table both `config.json` and the settings channel use), host-unit-tested. |
| `src/config.h` | `AppConfig` + LittleFS JSON loader (`/config.json`). Add a config field here. |
| `src/storage.{h,cpp}` | One-shot LittleFS mount helper. |
| `src/token_store.{h,cpp}` | OAuth tokens in `/tokens.json` + config fallback. |
| `src/settings_store.{h,cpp}` | Settings-page and settings-channel overrides in `/settings.json`, overlaid on `AppConfig` at boot. |
| `src/clock_sync.{h,cpp}` | NTP bootstrap + RTC resync; `clockSyncValid()` gates all TLS. |
| `src/wifi_setup.{h,cpp}` | WiFi config UI (scan list, button-based password entry). |
| `src/frame_dump.{h,cpp}` | `-DFRAME_DUMP` screen walker streaming canvases over USB CDC. |
| `src/diag.{h,cpp}` | **TEMPORARY** freeze diagnostics (RTC breadcrumbs + stall reporter). Still load-bearing — see invariants. |
| `src/ota.{h,cpp}` | Wireless firmware update (ArduinoOTA). Pauses the pollers, paints the progress screen, flushes tokens before the reboot. |
| `src/hw/` | Drivers: `display`, `input`, `power`, `rtc`, `net`, `expander`, `pins.h`. |
| `src/voice/` | I2S output (ES8311) + boot-synthesised `chime.*`. The chimes stream on their own task, never from `loop()`. |
| `src/boards/` | Board-specific pin definitions. |
| `fonts/` | **Generated** LVGL Montserrat fonts (see `docs/text-lvgl.md`). Never edit; excluded from search via `.ignore`. |
| `test/` | Host unit tests (`pio test -e native`): `test_util` + `test_poller`. |
| `tools/` | PC-side Python tools, the OpenCode plugin, and `build_fonts.py`. |
| `docs/` | Subsystem deep dives (see below). |

## Invariants

Hard rules — breaking one of these has already caused a real bug. Read the
linked deep dive before changing the area.

- **All text goes through LVGL** (Montserrat 4bpp via `src/ui/lvgl_text.*`), and
  the text helpers take/return *logical* units — they multiply by `UI_SCALE`
  internally. u8g2 is gone; do not reintroduce 1-bit fonts.
- **Rendering is state-driven and full-frame.** Re-render only when
  `uiFrameKey()` changes; push the whole 368×448 window in one QSPI transaction.
  No dirty rectangles, and don't raise the QSPI clock past the 40 MHz default.
- **The panel is only dimmed, never blanked** (idle, or otherwise), so it stays
  glanceable. No IMU/gestures — touch + the keys (Key1 cycles; the left/right
  side keys step the page axis).
- **Network fetches only run on the fetch task** (`src/fetch_task.*`). `loop()`
  schedules and harvests. Never fetch inline; never touch the display, I2C or
  LittleFS from the fetch task (flash writes come back via
  `fetchTaskPendingSave()`).
- **A chime streams on its own task, never from `loop()`.** One chunk is 16 ms of
  audio and a `loop()` iteration is `delay(16)` *plus* a render and a full-panel
  push (16–70 ms), so a loop-driven writer always falls behind, the I2S DMA
  underruns once per iteration and `auto_clear` fills the holes with zeros — a
  ~58 Hz rasp, not silence. `chimePlay()` only posts to the task; the task owns
  the I2S writes and the PA. `tools/chime_analyse.py` is how that is measured.
- **Every blocking phase must be bounded.** `setHandshakeTimeout()` takes
  **seconds** (not ms); DNS gets its own deadline. Worst case per request is
  bounded — see `docs/threading-fetch.md`.
- **Chain-verify outbound TLS** against the ESP-IDF CA bundle. There is no
  `setInsecure()` — do not reintroduce it.
- **A plausible clock is required before the first fetch** (cert validity dates).
  Keep the poll schedule gated on `clockSyncValid()`, and keep the offset passed to
  `clockSyncSetOffset()` (config `tz_offset_min`) consistent with what
  `hwRtcWrite()` stores — the RTC holds *local* wall time, so the two halves have
  to agree or the boot seed is off by the difference until NTP corrects it.
- **Radio: `MIN_MODEM` while idle, awake for each fetch, `WIFI_POWER_11dBm`.**
  `MAX_MODEM` was measured out — every poll timed out. The knobs are
  `APP_WIFI_TX_DBM` and `netRadioWake()`/`netRadioRest()`; re-measure
  `http: … tls=…` with `tools/link_probe.py` before changing either, and read the
  boot line's `bssid=` first — a stale panel is at least as likely to be the AP
  as the firmware (docs/power.md).
- **One fetch job in flight.** A poller timer is only marked run once
  `fetchTaskStart()` accepts it. Keep the poll policy in `src/poller.cpp` and
  keep `test/test_poller` green.
- **Roaming keys on transport health, not rssi.** The trigger is `ROAM_FAILS`
  consecutive fetches that died on the path with no success in between
  (`httpTransportFailed()`), and the actor is `netRoam()` pinning a *different*
  BSSID of our own SSID. Do not add an rssi threshold to it: in the sample that
  motivated it the dead AP measured inside the good AP's band, and the whole
  point is that rssi cannot tell them apart. See docs/network-polling.md.
- **The boot PWRON press must not power the board off.** `loop()` consumes the
  AXP IRQ the boot press latched and only acts on a fresh one.
- **Settings live in `/settings.json`, never back in `config.json`.** Both the
  on-device Settings page and the settings channel (`status_server` →
  `applyDeviceSettings()` in `main.cpp`) write overrides to their own file and
  overlay them on the config at boot, so the packed
  `data/config.json` stays the single source of the *configured* values that
  `tools/uploadfs_guard.py` reasons about. Clearing an override must re-derive
  `s_cfg` from `s_cfgBase`, or the old value sticks. The write is flash, so it runs
  on the loop task (the HTTP handler or Settings-page touch), like the token flush
  — never the fetch task. `applyDeviceSettings()` also republishes the partial set
  to `statusChannelSetSettings()` so the two entry points cannot drift.
  **WiFi credentials are the one thing that goes the other way**: they are an
  instruction to act, not an override, they are a secret that has no business in a
  readable overrides file, and they are stored in NVS (`netSaveCred()`, only once
  the association succeeds) — see `src/parse/wifi_cred_parse.h` and
  docs/pc-bridge.md. Neither path may run the radio from inside the request
  handler: the credentials a request carries are applied at the bottom of
  `loop()`, after the reply that authorised them is out.
- **The 7D usage view is an observed history, not an estimate.** `usage_day.cpp`
  derives daily buckets from weekly-meter deltas, treats a drop as a weekly reset,
  and keeps offline days explicit (`samples == 0`) instead of drawing zero spend.
  Its LittleFS writes stay on the loop task; changing `tz_offset_min` clears the
  week because local-midnight buckets from two offsets are not comparable.
- **`uploadfs` erases the device's rotated tokens.** Run `authorize.py` first
  (see the token-lifecycle warning above); the `uploadfs` guard enforces it.
- **The device channel is one implementation with two transports.** `status_channel.cpp`
  is the shared implementation (HMAC auth, state machine, settings/WiFi dispatch);
  `status_server.cpp` (HTTP) and `ble_status.cpp` (BLE) are thin transports that
  hand it a query + HMAC pair. Auth, validation and transitions live in
  `status_channel.cpp` and nowhere else. Adding a request kind means one branch in
  `statusChannelHandle()`, not one per transport — the WiFi credentials request
  (`src/parse/wifi_cred_parse.h`) is the worked example, and it is also why a
  transport must never log a raw query it does not understand (`wifiQueryForLog()`).
  BLE is unencrypted on purpose — the HMAC is what authorises a
  request, so bonding would buy nothing and would only reintroduce the pairing
  ceremony this exists to avoid. A BLE write arrives on the BT task: copy it there,
  handle it in `loop()` (`bleStatusUpdate()`), exactly like an HTTP request, because
  a settings write is flash. The agent context (`?agent=…`, `src/parse/agent_parse.h`)
  is the second worked example; it is a *separate kind* rather than more fields on
  `?state=` because a state ping signs only the state word. It follows `?state=`
  into bench mode when `status_key` is empty (it is ephemeral, unlike settings),
  so it must not be given the settings channel's "no key, no write" rule.
- **Network text is only ever drawn through the signed parsers (`agent_parse.h`,
  `notice_parse.h`).** Those two screens are the places a string of unknown length
  and provenance reaches the rasteriser, so the text is signed over the whole query
  (never admitted through the value-only `?state=` signature), control bytes are
  stripped, the field caps keep a fully percent-encoded request inside
  `STATUS_QUERY_MAX`/`BLE_FRAME_MAX`, and the card clips to the panel width itself
  instead of trusting the client. Do not add a second path for drawing remote text.
  A notice is the one remote string that **lingers**, so it must carry a TTL
  (mandatory in the parser, expired in `statusChannelTick()`): an unexpiring notice
  is a lie waiting to happen, and the page draws a countdown rather than trusting
  the text to age by itself.
- **One agent state, many sessions.** The screen's state is the aggregate of the
  session table (`agent_sessions.h`): any waiting wins, else any running, else idle;
  a session silent for 45 min is dropped without a chime. Key1 dismisses the
  *screen* and a heartbeat must not re-open it — only a state change does (that is
  what `generation` is for). The dismissal is a view flag
  (`statusChannelDismissed()`), **not** a reset of the state machine: clearing the
  machine is what used to lose the completion chime for a run you dismissed. Do not
  go back to one last-wins state: two OpenCode windows is a real setup and one
  window's `done` must not clear the other's `running`.
- **One card per session, and running is ambient, waiting is modal.** The agent
  screens are a stack of cards (`statusChannelAgentCards()` → `drawAgentCard()`):
  card 0 is the aggregate owner, and the order (waiting first, blocked longest
  first, then running, most recently heard from first) lives only in
  `agentSessionsOrder()`, so the owner and the first card cannot disagree. Only
  **waiting** owns the panel indefinitely; **running** owns it for `AGENT_HOLD_MS`
  (3 s, the "it started" confirmation) and then hands it back to the dashboard with
  the status bar's chip (`s_env.agentNote`) carrying the count. That split is the
  point: with several windows, a permanently occupied panel is a panel that shows
  nothing, and the chip also keeps "needs you" honest after a Key1 dismissal (it
  reads the *table*, not the state machine). The hold is armed from the **newest
  session start** (`agentSessionsLastStart()`), and every session's own edges —
  entering running/waiting and completing (`endedRev`) — wake the panel, because
  the aggregate state cannot see a second window starting or a completion in the
  middle of a multi-session day. A heartbeat must stay silent: no wake, no chime,
  no re-opened screen. The horizontal axis (swipe, side keys,
  tap) steps cards while they are up — never pages underneath, which was input
  with no feedback. The selection is pinned by session token, not by index, or a
  session entering waiting would swap the card under the reader's eyes. Keep the
  per-session waiting chime (`enteredWaiting` out-parameter): the aggregate
  transition only rings for the first question, and the second one used to arrive
  in silence. **Every other session edge is opt-in** (`chime_edges`, default off):
  a start and a mid-run completion queue `STATUS_EV_START` /
  `STATUS_EV_SESSION_(DONE|FAILED)`, and `main.cpp` is the only place that decides
  whether they play — the state machine stays free of config. Keep that split: the
  `pending` slot is single, so `statusMachineQueue()`'s ranking (fail > done >
  waiting > session edges > start) is what stops a cue that will be dropped from
  masking one that would have played.
- **`src/diag.*` is temporary but load-bearing** — it is what makes a wedged
  fetch or a frozen UI diagnosable over USB CDC. Don't delete it while the
  watchdog still relies on its breadcrumbs.
- **OTA only replaces the app.** `ArduinoOTA::handle()` blocks `loop()` for the
  whole transfer and writes flash, so it runs on the loop task only (never the
  fetch task), it pauses every poller for its duration, and the token flush
  before its reboot is what keeps the rotated refresh token alive. The same flush
  runs before the power key's `hwPowerOff()` (`flushPendingTokens()` in
  `main.cpp`): both end the app's life with a rotation still in the fetch task's
  hand-off slot otherwise, and a *spent* token on the next boot revokes the whole
  family. The partition table and LittleFS are USB-only; there is no rollback. The
  endpoint never runs unauthenticated: a missing/short `ota_password` disables it.

## Deep dives (docs/)

Read the relevant one before changing that area:

- [docs/ui-navigation.md](docs/ui-navigation.md) — pages, weather cards, the agent cards (one per session, modal vs ambient), the clock page's device identity (LAN address + BLE state), the usage page's spend/pace/OVER rules, the health page (and its quantised frame key), trend page, no-IMU note.
- [docs/power.md](docs/power.md) — power key, display power/heat, dim rules, radio.
- [docs/text-lvgl.md](docs/text-lvgl.md) — the LVGL rasteriser, fonts, `fonts/` build hook.
- [docs/threading-fetch.md](docs/threading-fetch.md) — fetch task, bounded blocking, safety nets.
- [docs/network-polling.md](docs/network-polling.md) — poll periods, idle backoff, WiFi scan.
- [docs/networking-tls.md](docs/networking-tls.md) — TLS/CA bundle, console API + auth, throughput.
- [docs/pc-bridge.md](docs/pc-bridge.md) — status endpoint, HMAC auth, chimes, plugin.
- [docs/debug-frame-dump.md](docs/debug-frame-dump.md) — `-DFRAME_DUMP` screen walker.

## PC-side tools

- `tools/authorize.py` — opencode console device-flow authoriser + `--check`
- `tools/link_probe.py` — sample the USB serial and report link health (attempts,
  per-host `tls=`, failures, rssi, per-AP split); `--cycles` resets the board per
  sample to get a failure rate in minutes
- `tools/uploadfs_guard.py` — `uploadfs` pre/post hook that refuses to flash a
  `config.json` token the device has already rotated away (run it bare to ask the
  same question by hand); see the token-lifecycle warning above
- `tools/chime_analyse.py` — measure a chime's dropouts in a phone recording of the
  device (demodulates one note, undoes its decay, reports depth/width/spacing and
  whether the I2S DMA was starved); the before/after check for the audio path
- `tools/opencode-plugin/` — OpenCode V2 plugin that drives the status endpoint
- `tools/monitor-send.sh` — the transport ladder as one command (HTTP last-good →
  learned/BLE IP → configured URLs → BLE one-shot); what the plugin spawns, and it
  appends one line per send to `~/.cache/esp32-usage-monitor/send.log` (always on —
  the host half of the `http-in:` console line, docs/pc-bridge.md)
- `tools/status-ping.sh` — signed status ping, for testing the device by hand
- `tools/status-notice.sh` — push/clear a Notice-page line (`--kind`, `--ttl`, `--left`)
- `tools/status-settings.sh` — read/change chime, its volume, brightness and the location over the
  signed settings channel (no `uploadfs`)
- `tools/wifi-setup.sh` — send the WiFi credentials from a PC keyboard over the same
  channel (BLE-first: it is the only transport a device without credentials has)
- `tools/status_stub.py` — local stand-in for the status endpoint (tests the plugin,
  `tools/status-settings.sh` and both HMAC forms)
- `tools/ble-bridge.py` — BLE side of the same channel (`ble_status.cpp`): holds the
  link and serves it on `http://127.0.0.1:8098`, so the plugin's last transport in
  `urls` is an ordinary HTTP endpoint; `--scan` / `--once` test it by hand
- `tools/check-hosts.sh` — verify the firmware's CA bundle still covers every host it talks to
  (reads the bundle out of the *built* library). Exits non-zero when a host needs a firmware update.
- `tools/build_fonts.py` — PRE `extra_scripts` hook that compiles `fonts/`.

## Tests / CI

CI (`.github/workflows/ci.yml`) runs `pio test -e native` and
`pio run -e esp32-usage-monitor` on every push/PR.

Host tests need **no hardware** and cover the dependency-free logic:

- `test/test_util/` — `src/util/` (epoch/date parsing, weather-icon kind, moon
  phase, AQI label, `Interval`, trend math, the even-burn pace, the trend-file
  line format) and the header-only `src/parse/` parsers (usage meters, wttr
  one-line, Open-Meteo forecast, moon/air JSON, notices, the agent session table).
- `test/test_poller/` — `src/poller.cpp` (selection priority + gates, backoff
  caps, cooldowns, the wedge ladder). `[env:native]` builds just that one
  firmware source via `test_build_src` + `build_src_filter`.

`platformio.ini` keeps the shared ESP32 settings in `[esp32_base]` (extended by
`[env:esp32-usage-monitor]`) so `[env:native]` does not inherit
`framework = arduino`; the native env instead pulls ArduinoJson only (needed by
`src/parse/`) plus `-Isrc -Isrc/util`.
