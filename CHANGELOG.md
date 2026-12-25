# Changelog

All notable changes to this project are documented here.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [0.7.0] - 2026-12-25

### Added

- **Cyber Aquarium page and prism mirror mode.** A full-color animated Aquarium
  page with a host-tested simulation engine (`src/aquarium/`), sprite generator
  (`tools/build_aquarium_sprites.py`), and touch/Key1 interactions driven by
  time of day, weather, moon phase and agent state. A hardware `MADCTL` prism
  mirror toggle is available on the Settings page and over the settings channel
  (`?mirror=0|1`), along with an Antigravity CLI hook (`tools/agy-hook.py`) that
  bridges agent events to the device status channel.
- **Battery percentage in the status bar and animated charging row.** Every
  dashboard status bar now shows the battery percentage alongside the clock,
  clipping titles and notes cleanly before the right-hand cluster, and the Clock
  page's charging battery row animates while on USB power.
- **A seven-day Usage trend.** Trend now switches vertically between the existing
  5H detail and a 7D daily-spend chart. Daily buckets come from weekly-meter
  deltas, survive reboot/OTA in `/usage-day.txt`, and keep offline days explicit
  instead of drawing them as zero spend.
- **An on-device Settings page.** Brightness, chime, volume, prism mirror and
  the opt-in session-edge chime can be changed directly on the panel. It shares
  the PC settings channel's validation and `/settings.json` override store,
  applies changes immediately and never rewrites `config.json`.
- **One agent card per OpenCode session.** The panel now shows a stack of cards —
  one breathing ring per live session, each with its own project, state and
  elapsed time — instead of a single aggregate screen that hid the second window.
  The horizontal axis (swipe, side keys, tap) steps the stack, the bottom row of
  dots says how many sessions there are, and `2/3` in the footer says which one is
  showing. Card 0 is the session the old screen showed (blocked longest when
  anything is waiting, else the most recently active), so a single session looks
  and behaves exactly as before. Ordering lives in one place
  (`agentSessionsOrder()`), so the owner and the first card cannot disagree.
- **A status-bar chip, so a working agent stops owning the panel.** `waiting` is
  still modal — it owns the screen until dismissed — but `running` only holds it
  for three seconds and then hands it back to the dashboard with `running` /
  `2 running` in the title bar. With two or three windows open the old behaviour
  meant the weather, the meter and the clock were never visible again. The chip
  also carries `needs you` / `2 waiting` (amber) after a Key1 dismissal — it reads
  the session table, not the state machine — and `esp32 done` for eight seconds
  after a completion in the middle of a multi-session day, which used to leave no
  trace at all.
- **Per-session wake and opt-in session-edge chimes (`chime_edges`).** Every
  session's own transitions (starting, entering waiting, completing) wake the
  panel even when another session is already active. An opt-in `chime_edges`
  setting (off by default, live over `?chime_edges=0|1` and the Settings page)
  adds chimes for session starts and mid-run completions.
- **End-to-end status request tracing.** Both the device (`http-in:`) and the
  host (`~/.cache/esp32-usage-monitor/send.log`) log every status request for
  debugging bridge delivery.
- **Release binaries attached by CI.** Pushing a `v*` tag now runs host tests,
  builds the ESP32-S3 firmware, packages both `app.bin` (OTA / `0x10000`) and
  a verified merged `factory.bin` (`0x0`, leaving LittleFS untouched) plus
  `SHA256SUMS.txt`, and attaches them to the GitHub Release.

### Changed

- **Key1 with the cards down re-opens them**, instead of only advancing the page.
- **The side keys and swipes step the agent cards while they are up.** They used
  to page *underneath* the animation, an input with no visible effect; the page
  underneath no longer moves at all while a card is showing.
- **The waiting chime is per session.** A second window asking a question while
  the first one's question was already on screen used to arrive silently.
- The waiting card now shows the project above the question, and both cards put
  the elapsed time on the right of the footer instead of centred.

### Fixed

- **Boot brightness matches the awake level.** `hwDisplayInit()` and
  `screenWake()` now share `BRIGHT_LUT[HW_BRIGHT_AWAKE]` so boot brightness and
  wake brightness cannot drift apart (including on the SH8601 vendor-init path).
- **Hiding the agent screen no longer loses the completion chime.** Key1 used to
  clear the state machine, and a completion only queues its cue while the machine
  still knows something was running — so a run you dismissed finished in complete
  silence. The dismissal is now a view flag (`statusChannelDismissed()`), and the
  machine keeps following the sessions.
- **Two OpenCode windows no longer share a session token.** The plugin's token was
  a per-process counter, so both windows called themselves `s1` and the device
  fused them into one entry: one window's `done` deleted the other's `running`,
  and two questions overwrote each other's text. It is now a per-process tag plus
  the counter (`k3fa1`, `k3fa2`, …).
- **The plugin heartbeats every session, not just the newest one.** With two
  sessions in one process, the older one silently aged out of the device's table
  while it was still working. The plugin also sends `done` for each session it
  knew when the process unloads, so closing a window takes its card down at once
  instead of 45 minutes later.

## [0.6.0] - 2026-10-20

Six additions, all built around one question: *is what I am looking at still
true?*

### Added

- **The Usage page says how old its numbers are, and the title bar refreshes.**
  `12m old` appears next to the title (yellow) once the last *successful* usage
  poll is older than the idle period plus a minute — a failed poll leaves the
  bars unchanged, which is exactly the case the old screen could not show. It
  draws nothing while the data is fresh, so a healthy page still repaints zero
  times. Tapping the title bar (the strip above the divider) polls that page's
  data immediately: `pollerForce()` clears the job's backoff as well as its
  timer, rate-limited to one tap per 5 s. The tap is swallowed by the pager, so
  it does not also turn the page — which required fixing the swallow itself
  (`pagerUpdate()` cleared it on the release frame, the very frame that consumes
  it, so wake-taps paged after all).
- **Week/month get a pace verdict.** The 5-hour **OVER** stays a projection from
  the rate this device measures; the longer meters now use an even-burn line —
  what is spent against how much of the window has elapsed (`elapsedPct()`,
  window lengths in `util/usage_pace.h`, ten points of slack). It is a stated
  assumption, not a measurement, which is why it is a second function instead of
  the 5-hour rate pushed through the first. The month uses 31 days so a 31-day
  billing month does not lose its verdict for the first day.
- **The Trend page survives a reboot.** `src/trend_store.cpp` persists the ring
  to `/trend.txt` as wall-clock epochs (the in-RAM ring is boot-relative), prunes
  it to the current 5-hour window at boot and rebases it onto the new boot's
  timeline via `trendNowSec()`, so restored and fresh samples share one clock.
  Writes are coalesced to every 5 minutes and flushed into the power-off and OTA
  paths; the line format is host-tested (`util/trend_store_util.h`).
- **Two OpenCode windows coexist.** `?agent=` carries a short `session=` token
  and the device keeps a table (`parse/agent_sessions.h`): any waiting session
  owns the screen, else the most recent running one; one window's `done` no
  longer clears another's `running`, and the thinking screen says `2 running`.
  A session silent for 45 minutes is dropped without a chime or a wake, and the
  plugin heartbeats every ten minutes so a long build stays alive. Key1 still
  dismisses the *screen*, and a heartbeat cannot re-open it — only a state change
  does (`generation`).
- **A Notice page, and `?notice=`.** `tools/status-notice.sh "Standup in 8 min"
  --kind meeting --left 480 --ttl 900` puts a short line on the panel and a
  countdown to the event that ticks locally; `--ttl` (mandatory, cap 24 h) is how
  long it may live, so it can never sit there pretending to be current, and
  `tools/status-notice.sh ""` clears it. Signed over the whole query like
  `?agent=`, sanitised by the same code, capped so a fully encoded request still
  fits `STATUS_QUERY_MAX`. It does not wake the panel.
- **A three-day forecast card**, between Now and Sun: `Today / Tomorrow /
  <weekday>` with hi/lo and rain chance. The data comes from Open-Meteo
  (`api.open-meteo.com`) rather than wttr.in's JSON, which is ~50 KB against the
  HTTP helper's 4 KB body cap; Open-Meteo returns the five daily arrays in ~530 B
  and takes the coordinates the moon API already has. New `FETCH_FORECAST` job
  with its own `poll_forecast_s` (default 3 h).

### Changed

- The page carousel is six pages (Weather · Usage · Trend · Clock · Notice ·
  Health) and the Weather page six cards; Health stays last.
- `pollerInit()` takes a `forecastMs`; `pollerSelect()` order is usage → weather →
  forecast → moon → air, and the per-job arrays are sized from the last
  `FetchJob`.
- `statusChannelTick()` runs every iteration to expire the notice and silent
  sessions, preserving any cue a request queued earlier in the same iteration.

### Fixed

- `pagerSwallowNextTap()` had no effect: the swallow was cleared at the top of
  the release frame, before the release handler read it, so a tap that only woke
  the screen also turned the page. The clear now exempts `justReleased`.

## [0.5.0] - 2026-10-20

### Added

- **The agent screens say what the agent is doing.** The OpenCode plugin now
  sends `?agent=1&state=…&repo=…&tool=…&note=…`, so "Thinking..." carries the
  project, the tool and how long the run has been going, and "Needs you" carries
  what it is waiting for (the permission's command, or the question) instead of
  leaving you to walk back to the keyboard to find out.

  It is a new request kind rather than more fields on `?state=`, and that is a
  security decision: a state ping keeps its original value-only signature — the
  device finds `state=running` anywhere in the query and signs just that word — so
  any other field in the same query would arrive unsigned, and a LAN peer who
  captured a ping could append `&note=…` and dictate what the panel says. The
  agent request is signed over the whole raw query (the settings rule); unlike
  settings it is *not* refused when `status_key` is empty — that rule protects a
  persisted write, while this is as ephemeral as the animation it decorates, and
  refusing it would break a keyless bench setup that worked before.
  `src/parse/agent_parse.h` owns the caps (repo 27 / tool 19 / note 51 chars, so
  a fully percent-encoded request still fits `STATUS_QUERY_MAX` and therefore the
  BLE frame), strips control bytes, and rejects an unknown state or an over-long
  field with a `400` that changes nothing; unknown *keys* are ignored, because
  nothing here is persisted and a newer client should be able to add a field. The
  card clips to the panel width itself rather than trusting the client's idea of
  a 184 px screen. A client that sends no context — an older plugin,
  `tools/status-ping.sh` — gets exactly the screens it had before.

  The elapsed time is measured on the device (`statusChannelThinkingSince()`), not
  taken from a host timestamp the device cannot check. `done`/`failed` carry no
  context on purpose, so the device's copy is cleared and the next run cannot show
  a stale repo. `question.asked`/`question.replied`/`question.rejected` now map to
  waiting/running too: a question blocks the agent exactly like a permission.

- **The Usage page shows spend, and warns before the window ends.** Each meter
  now carries `$used/$limit` next to its reset countdown — not on the label's
  line, where the percentage's font and right alignment would collide with it —
  and the five-hour row can show an **OVER** tag when the current rate projects
  past the limit before the reset.
  The pace verdict is only computed for the five-hour meter: it is the only
  meter whose rate the device measures, and fabricating one for the
  weekly/monthly counts would be worse than showing none. It is `unknown` (no
  tag) rather than `on track` when there is no measured rate yet, because a fresh
  boot is not evidence of safety (`src/util/usage_pace.h`, host-tested). The rate
  comes from the same ring the Trend page reads (`trendBurnPerHour()`), so the
  two pages cannot disagree.

  Crossing 80 % and 100 % of the rolling meter plays a cue once per window, from
  `src/util/usage_alert.h` (also host-tested). A roll-over is detected from the
  meter losing spend, not from its countdown: two consecutive windows of the same
  length report the same countdown. The cues reuse the attention sounds
  ("needs you" taps at 80 %, the low note at 100 %) rather than adding a fourth
  note — a dedicated pair can follow if daily use finds them ambiguous. It
  respects `chime`, fires only on a successful poll, and seeds from the boot state
  so a device that powers on into a 96 % meter does not beep at every power-on.

- **A Health page** (the fifth page, after Clock) that replaces reaching for a
  USB cable: WiFi rssi (or `down`), uptime, free heap (internal / PSRAM), the
  outcome and age of the last fetch, that fetch's DNS and TLS timings, the
  firmware version, and a footer for `token ok • BLE on`. All of it used to be
  visible only over USB CDC (`diag`'s periodic line, `tools/link_probe.py`), which
  is exactly the cable you do not want to fetch when the panel looks stale. It is
  read-only by construction — nothing on the page starts a fetch, writes flash or
  touches the radio.

  The data comes from `main.cpp`'s `refreshEnv()` filling a `HealthData`, not from
  `src/diag.*`, which is documented as temporary and expected to be deleted. The
  HTTP phase timings are a best-effort cross-task read of single aligned 32-bit
  stores (`httpLastTimings()`) — a value can be one refresh stale, never torn, and
  nothing acts on it. Health is the only page whose content moves on its own, so
  `uiFrameKey()` mixes its fields in — but only while Health is visible, and only
  after rounding (uptime to the minute, rssi to 5 dBm, heap to 4 KB/64 KB, fetch
  age to 10 s), which keeps the "a static minute costs zero renders" property that
  pays for the animation screens.

## [0.4.0] - 2026-10-19

### Added

- **The WiFi passphrase can be typed on a PC instead of the setup screen's
  character grid.** `tools/wifi-setup.sh <ssid> <pass>` sends it over the device
  channel as a new signed request kind — `?wifi_ssid=…&wifi_pass=…` — and
  `--forget` clears what is stored. Over BLE, because that is the only transport a
  device with *no credentials* has: `ble-bridge.py --once` needs no network at
  all, while HTTP is tried first for the case where the device is already on the
  air. This is what makes the 4×32 grid, ~60 taps for a WPA2 passphrase, an
  option rather than the only path.

  It is its own kind rather than another settings field
  (`src/parse/wifi_cred_parse.h`, one branch in `statusChannelHandle()`), because
  the two are opposites in every respect that matters: a settings override is a
  value persisted to the readable `/settings.json`, while this is an instruction
  to act and a secret — it goes to NVS through `hw/net.h`
  (`netSaveCred()`, and a new `netForgetCred()` that also clears the driver's own
  copy of the AP config), and only **after** the association succeeds, so a typo
  cannot replace a working network with a useless one. Auth is the same as
  settings: no `status_key`, no credentials (403), because pointing the device at
  an attacker's AP is worse than a wrong brightness.

  Nothing about it runs in the request handler: `WiFi.begin()` blocks while it
  tears the old link down, and over HTTP that link is carrying the reply to the
  request — so the handler records the request and `loop()` applies it at the
  bottom of the iteration, after both transports have answered. The passphrase
  also stops being a logging concern: `wifiCredDescribe()` redacts it in the reply
  body and `wifiQueryForLog()` in the BLE transport's frame log (`status_server`'s
  settings line prints raw queries, which is fine for `chime=0` and would not have
  been here). The query buffer and `BLE_FRAME_MAX` grew to fit a fully
  percent-encoded 32-byte SSID plus 63-byte passphrase, and an over-long request
  now gets `414` instead of being silently treated as a health probe.

- **Selecting the network the device already has a passphrase for prefills it.**
  The password page used to be reset to empty on every visit, so reconnecting to a
  known SSID — the common case after a scan, or after the boot grace period
  expires — meant retyping the whole passphrase. `WifiState` now carries the stored
  passphrase, and `beginPassEntry()` (which also de-duplicates the tap and key
  paths) fills the page in, still masked and still editable. ~6 lines, and it
  removes most of the typing that motivated the channel above.

- The setup screen says where the other path is: the scanning, "no networks" and
  connecting screens now carry `Set from a PC instead: tools/wifi-setup.sh` — the
  password page itself has no room left (its char grid, group tabs and
  DEL/Connect row already run to the safe area's bottom edge).

- **`tools/chime_analyse.py`, so a chime complaint becomes a number.** The
  "still crackles a bit" that the streaming fix below was chasing had been argued
  about by ear twice; this demodulates one note out of a phone recording of the
  device, undoes its exponential decay and reports the dropouts left in the
  envelope (depth, width, spacing) with a verdict: periodic notches at a
  writer-like cadence mean the I2S DMA is being starved. Stdlib only, takes the
  `.m4a` straight from the phone (`afconvert` on macOS) or any WAV, runs in
  ~0.1 s, and exits non-zero on a bad chime so it can gate a re-test.

### Changed

- **The chime waveform now reaches full scale.** `addNote()` normalised its
  harmonic mix (`sin x + 0.18·sin 2x + 0.07·sin 3x`) by an arbitrary `1.25`, but
  that mix actually peaks at **`1.0261`** (computed numerically at high
  resolution, at `x ≈ 64.49°`), so every volume level was `20·log10(1.25/1.0261)
  ≈ 1.7 dB` below what its number claimed and `amp = 1.0` meant 82 % of full
  scale. It now divides by the true peak, so `amp = 1.0` is genuinely full scale
  and the *unchanged* `VOL_GAIN` table is 1.7 dB louder at every level — if
  level 3 now reads a step too hot, `?volume=2` is the drop-in answer rather than
  a rebuild. Nothing can clip afterwards: the mix is unit-peak by construction
  (`|w| ≤ 1.0`), `env ≤ 1.0`, `amp ≤ 1.0` and the largest table gain is `0.75`,
  so `amp · env · w · 32767` tops out exactly at `int16_t`'s own maximum 32767.

- The association block in `loop()` is split into what happens once per boot
  (the HTTP listener, mDNS, the OTA endpoint) and what happens on every
  association (clock sync, forcing the pollers). A re-provision from the channel
  associates a second time, and `MDNS.begin()` errors on a second call rather than
  no-op'ing, so the two had to stop living in the same `if`.

- **Chimes are struck notes now, not beeps — and their loudness is a setting.**
  The old cue was a flat, equal-level tone at 1320 Hz with 12 ms edges, which is
  close to worst case for a tiny speaker and read as an alarm. `src/voice/chime.cpp`
  now synthesises a *struck* note: 8 ms attack, exponential decay over ~a third of
  the note, and a little 2nd/3rd harmonic over the fundamental (a pure sine is what
  made it sound electronic). Pitches came down — `done` is 660 → 990 Hz,
  `failed` a single 330 Hz note with a long decay, `waiting` two soft 880 Hz taps —
  and the default amplitude is `0.40` versus the old fixed `0.75` — and since the
  envelope decays, a cue now carries roughly **11 dB less energy** than the beeps
  it replaces (measured: peak 0.30 vs 0.75 full scale, and no clipping at any
  level).
  Loudness is now `chime_volume` in `config.json` or the `?volume=` setting
  (0..5, default 3), applied live over the settings channel, so it can be tuned
  without touching the filesystem. This supersedes the "plain buzzer beeps" entry
  below.
- **Chimes no longer crackle, and are plain buzzer beeps.** The distortion was
  the ES8311 DAC volume: reg `0x32` is dB-scaled (`0x00` = −95.5 dB, `0xBF` =
  0 dB, `0xFF` = +32 dB), and `src/voice/i2s_audio.cpp` wrote `0xD8` — which is
  **+12.5 dB of digital gain ahead of the DAC**, clipping every waveform
  regardless of its amplitude. It now writes `0xBF` (0 dB) and the synth drives a
  near-full-scale PCM instead. On top of that the synthesis is a flat tone with a
  raised-cosine fade in/out, one longer low beep for `failed` and a rising
  two-beep / double-blip pattern for `done` / `waiting`; only one cue plays at a
  time and the PA is held open until the DMA has drained on silence, so there is
  no overlap or click.
- **"Thinking…" / "Needs you" breathe instead of strobing.** Both agent-activity
  screens are now a soft ring (a dim halo plus a brighter core) whose radius and
  brightness rise and fall on a sine — a cool blue for running, amber for
  waiting. The old 5 Hz on/off blink and the 900 ms hard blink are gone.

### Removed

- **The 555 clip-art.** `data/555.raw`, the `loadImg555()` blitter in
  `src/ui/cards.cpp`, and the leftover source assets `tools/555.png` /
  `tools/555.mp3` are deleted, along with the now-unused
  `ScaledCanvas::draw16bitRGBBitmap()` wrapper. The "Thinking…" screen no longer
  reads the filesystem at all.

### Added

- **The device channel over BLE, for a host the LAN cannot reach.** `?state=` and
  the settings channel are now served over a GATT service as well as HTTP
  (`src/ble_status.cpp`), so a PC that cannot reach the device over IP — a VLAN
  boundary, a blocked mDNS, an AP that associates and then carries nothing — can
  still drive it. Scope is only what the *host* initiates: usage/weather/moon/air
  are fetches the device makes to the internet and still need WiFi, and OTA
  remains LAN/USB.

  Both transports hand a query plus its HMAC pair to `statusChannelHandle()`
  (`src/status_channel.h`), so the auth rules, the settings validation and the
  state machine are one implementation rather than two. **No pairing**: the
  service asks for no bonding and holds no encrypted characteristics, so a macOS
  app connects and writes without the system ever showing a dialog — what bonding
  would have bought is already the application-layer HMAC, which the frame
  carries instead of relying on the link.

  On the PC side `tools/ble-bridge.py` holds the link and serves the same channel
  on `http://127.0.0.1:8098`, and the plugin's single `url` became an ordered
  `urls` ladder (the LAN first, then any other address, then the bridge) with a
  penalty box for a transport that failed, and in-order delivery so overlapping
  events cannot each pay the same dead transport's timeout.

  What this cost, all measured on the device: the advertisement has to be built by
  hand — the library's implicit scan response copies `service_uuid_len` into
  itself and comes out 36 bytes with a 128-bit service UUID, over the 31-byte
  limit, at which point IDF rejects it and `start()` returns *before* calling
  `esp_ble_gap_start_advertising()` (silently: `CORE_DEBUG_LEVEL=0` compiles that
  `log_e` out) — the device also advertises a manufacturer marker because macOS
  does not report 128-bit service UUIDs reliably, the advertiser must not be
  re-armed periodically (it churns `ADV_START_COMPLETE` and makes the device
  *less* visible), and a cold BLE connect costs 8-15 s against ~0.5 s warm, so the
  client's fallback budget is 30 s and the bridge keeps the link. The stack takes
  ~68 KB of internal RAM (228 KB → 159 KB at bring-up), which is affordable here
  but not tunable — it lives in the prebuilt platform libraries. `ble_status` in
  `config.json` turns the peripheral off (`-DDEFAULT_BLE_STATUS=0` does it for a
  build, without the `uploadfs` that editing the config would need).
- **The clock page shows the LAN address and whether the BLE fallback came up.**
  mDNS does not cross a VLAN boundary, so `usage-monitor.local` can simply not
  resolve, and the address was otherwise only in the boot log. It is packed into
  `UiEnv::ipv4` and mixed into `uiFrameKey()`, so a DHCP change repaints the page
  on its own.
- `tools/serial_capture.py --reset-run` reboots the board into the application.
  Reading `/dev/cu.usbmodem*` does **not** reset this board, and `pio run -t
  upload` cannot be used while a capture holds the port, so there was no way to
  capture a boot log without pressing the button.
- The `diag:` line carries `iheap=` (internal heap — `heap=` is PSRAM-dominated
  and says nothing about what Bluedroid and mbedTLS compete for) and `ble=` (`off`
  / `failed` / `up`), and the BLE info characteristic reports `fw=… ip=… auth=…
  ble=… iheap=… bt=…`, so the device can be interrogated without a serial console
  at all.

- **A signed settings channel on the status endpoint.** The chime, the awake
  brightness and the whole location can now be changed over the network instead
  of by editing `data/config.json` and running `uploadfs` (which erases the
  device's rotated OAuth token — see the guard below):

  ```
  tools/status-settings.sh                        # what is overridden right now
  tools/status-settings.sh chime=0 brightness=3
  tools/status-settings.sh place=Shanghai lat=31.2304 lon=121.4737
  tools/status-settings.sh place=                 # clear: back to config.json
  ```

  `src/parse/settings_parse.h` is the whole decision — key names, ranges,
  "lat and lon belong together", clearing, and the "a typo changes nothing"
  all-or-nothing rule — and is host-tested (16 new cases); `src/settings_store.*`
  persists the overrides to `/settings.json` and overlays them on `AppConfig` at
  boot, so they survive a reboot and clearing one restores the configured value
  without `config.json` ever being rewritten (it is the packed file the uploadfs
  guard reasons about). Accepted changes are applied live: chime, brightness, the
  request paths, an NTP resync for a new timezone, and a forced round of polls so
  the panel does not sit on the old place until the next weather period. A
  settings request is signed over the **raw query string** rather than a single
  value (so every field is bound to the key), while `?state=` keeps its original
  value-only signature and the OpenCode plugin is untouched; with no `status_key`
  the channel answers `403` instead of accepting an unauthenticated write.
  `tools/status-settings.sh` is the client and `tools/status_stub.py` now checks
  both signature forms, so the tool is testable without hardware.
- **The location is config, not code.** `place`, `lat`/`lon`, `tz_offset_min`,
  `waqi_station` and `air_label` now come from `config.json` instead of being
  written into the firmware: `place` is both the wttr.in query and the status-bar
  title, `lat`/`lon`/`tz_offset_min` are what the MET Norway request and the
  PCF85063 wall time are built from, and `waqi_station` (+ `air_label`) selects
  the aqicn.org feed the Air card reads. The defaults are the values the firmware
  used to hard-code (Beijing, 39.9042/116.4074, UTC+8, `@3303`), so an existing
  `config.json` without the block behaves exactly as before. The request paths
  that carry them are built by a new host-tested `src/util/loc_util.h`
  (percent-encoding, the `%2B08:00` offset form, and the two API paths), with
  tests in `test/test_util`. `clockSyncSetOffset()` now installs the timezone, and
  the RTC seed moved *after* `loadConfig()` so the boot clock is interpreted with
  the configured offset rather than the compiled-in one.
- **`uploadfs` guard (`tools/uploadfs_guard.py`).** `uploadfs` erases LittleFS,
  `/tokens.json` with it, so the rebooted device falls back to the `refresh_token`
  in `data/config.json` — which is only still usable if the device has *not*
  booted since it was written. Push a config the device has already claimed and
  the fallback refresh gets `invalid_grant`, which revokes the whole OAuth family
  and costs a full `authorize.py` round trip; on screen it just looks like the
  meters went empty, which is a long way back to the cause. Wired into
  `platformio.ini` as a PRE/POST action on the `uploadfs` target (state in
  `.uploadfs-state.json`, host-side only — everything under `data/` is packed into
  the image), it blocks the flash when the token in `config.json` is the one last
  pushed, and records the pushed token after a successful upload: the second
  `uploadfs` of an unchanged config is the fatal one, and that is precisely the
  case it can see. `ESP32_ALLOW_STALE_TOKEN=1` bypasses it for a deliberate
  re-flash, and running the script bare answers the same question without
  uploading. It cannot know about tokens pushed before it existed, so the very
  first upload of an already-claimed config still needs `authorize.py`.
- **Radio diagnostics and a link probe.** `diagSetNet()` now carries the RSSI, so
  every periodic line ends in `rssi=`, and the boot line prints `bssid=` beside
  the IP — the two numbers that separate "the link is fading" from "we are on a
  different AP". `tools/link_probe.py` samples the USB serial and reports
  attempts, per-host `tls=` spread, failures, rssi range, fetches per boot and a
  per-AP split; `--cycles` resets the board once per sample (boot forces all four
  pollers) to buy a failure rate in minutes rather than one attempt a minute. It
  reports its own blind spots too: windows that roamed between APs, and reset
  windows that censor attempts slower than the window. It paid for itself on the
  first run: the "stale panel" episodes turned out to be an AP the device
  associates with and then cannot pass TCP/TLS through, not a firmware fault —
  see `docs/power.md` for how to read the `bssid=` that proves it.
- **AP re-selection (roaming).** An ESP32 has no 802.11k/v/r, so it stays on
  whichever BSSID it picked until the link dies — which is how a distant office
  AP that associates and then carries nothing can strand the device for hours
  with a stale panel. After `ROAM_FAILS` (3) consecutive fetches that died on the
  path with no success in between, `loop()` scans and re-associates pinned to the
  strongest *other* BSSID of our own SSID (`netRoam()`, falling back to un-pinned
  selection if that AP has vanished), then holds off for `ROAM_COOLDOWN_MS`
  (3 min) whether or not it moved. The trigger is transport health and
  deliberately not rssi — the dead AP in that sample sits inside the good AP's
  band — and a 5xx does not count towards it, because it proves the AP carried
  the request. The policy is host-tested alongside the backoff ladder.
- **The Usage page says when the meter needs re-authorising.** A refused refresh
  token (a 400 from the token endpoint, in practice `invalid_grant`, or a device
  that was never authorised) is terminal: no poll will ever fill the bars again, and the page drew exactly the same three
  grey rows as a fetch that is merely still in flight. It now replaces them with
  `AUTH NEEDED` (or `AUTH EXPIRED` when it had data to lose) and the way out —
  `run tools/authorize.py` / `then uploadfs` — which is the one thing the guard
  entry above concedes it cannot fix, since the cause was several steps removed
  from the symptom. Same shape as the Air card's missing-`waqi_token` message, and
  the state comes from `fetchTaskTokensValid()`: only a dead token clears it, so a
  network failure cannot raise a false alarm. The hand-off from working to dead
  also plays the `failed` cue once, so a device that stops updating is noticed
  without walking over to read the panel.

### Changed

- **The station is awake for the duration of each fetch**
  (`netRadioWake()`/`netRadioRest()`, `hw/net.cpp`). `MIN_MODEM` still sleeps
  between DTIM beacons and that wait is paid on every round trip of a TLS
  handshake; the radio does not sleep for the ~5 s a fetch actually uses the
  link. Measured on one AP: opencode.ai `tls` median 3043 ms → 2159 ms and 3/26
  failed → 0/24. One arm each and at different times, so treat it as
  re-measure-me rather than proven (docs/power.md).
- **`APP_WIFI_TX_DBM`** replaces the inline `WIFI_POWER_11dBm`, so a weak-signal
  site can raise TX power from `platformio.ini` instead of editing `main.cpp`.
  Default unchanged: that sample found no correlation between rssi and failures,
  and the failures it did find were an AP that never completes a connect.

### Fixed

- **A slow HTTP client can no longer freeze the panel.** `readRequestHead()`
  bounded each byte (60 ms) but not the whole head, so a peer dribbling one byte
  at a time could hold `loop()` for ~90 s — a frozen UI with no fetch in flight,
  the one thing the fetch-task split exists to prevent. The head now has a 1 s
  wall-clock deadline; a normal LAN request uses a few milliseconds of it.

- **`config.json` and the settings channel now agree on what a number is.**
  The settings path range-checked everything; the config loader took
  `doc["lat"] | cfg.lat`, and ArduinoJson's `|` turns `"north"` into `0` — a
  valid coordinate. Both paths now share `src/util/config_limits.h` for
  lat/lon/tz and the poll periods, and the loader keeps the default (with a
  `config:` line) instead of accepting a typo. A zero poll period is rejected
  rather than turning the fetch queue into a busy loop. `/settings.json` gets
  the same treatment: a non-numeric `lat`/`lon`/`tz_offset_min` now fails the
  load instead of silently becoming 0.

- **A validly signed WiFi request could be rejected for being long.**
  `authorizePayload()` built `"<query>|<ts>"` in a fixed 288-byte buffer, while a
  fully percent-encoded 32-byte SSID + 63-byte passphrase query reaches ~317 —
  so the HMAC of a correct request could not be computed and the device answered
  `401`. The buffer is now sized from the shared `STATUS_QUERY_MAX`.

- **A BLE write can no longer tear the frame `loop()` is copying.** The ATT stack
  acknowledges a write as soon as it accepts it, so "write with response" keeps a
  well-behaved client in step but does not stop a retrying one; the copy is now
  one short critical section on both sides. The channel itself (auth, a possible
  flash write) still runs outside it.

- **The device channel has a home.** Auth, the state machine and the
  settings/WiFi dispatch moved out of `status_server.cpp` into
  `status_channel.cpp`; `ble_status.cpp` no longer includes the HTTP server's
  header to ask whether auth is on. The request-head parser, the BLE framing and
  the state transitions are header-only and host-tested (the security-critical
  routing now has tests instead of only a comment).

- **A failed weather poll no longer costs 30 minutes.** `pollerResult()` applied
  only a cooldown and never re-armed the job's own timer, so the gap between
  attempts was `max(cooldown, interval)`. Since the weather/air/moon intervals
  (30 min / 60 min / 12 h) dwarf anything the backoff ladder can produce, the
  ladder was dead code for every job but the 60 s usage meter: one transient
  failure on the burst that follows association meant 30 minutes of "no weather"
  while opencode's meters repaired themselves in a minute, and the only fast fix
  was a reconnect (which runs `pollerForceAll()`). A failure now re-arms the
  timer, so the cooldown paces the retry — 60 s after the first failure,
  doubling to a 16 min ceiling — and the cooldown still gates it, so this cannot
  hot-loop (`test_failure_rearms_timer`). wttr.in and MET Norway also get three
  attempts per poll instead of one, to absorb the cheap transient kind (a 503
  burst, an empty body); that is bounded at ~170 s against the 240 s watchdog
  deadline, the same order as the usage poll that refreshes its token twice.

- **The power key flushes a rotated token before the PMU cuts the rails.**
  Refresh tokens are single-use, so the one in `/tokens.json` is already spent the
  moment the worker exchanges it — the *new* one used to live only in the fetch
  task's RAM until `serviceFetch()` wrote it from the main task (LittleFS is not
  thread-safe), and a shutdown in between took it with it. OTA has always flushed
  that hand-off slot from its stop callback because the reboot would otherwise
  lose the token; `hwPowerOff()` had no such step, and unlike OTA there is no next
  boot to rescue it — the device comes back holding the token it already used,
  which is precisely the reuse that revokes the family. Three parts, because the
  slot alone was not the whole window: the worker now publishes a rotation the
  moment it has been parsed (`apiSetTokenRotatedHook()` → `handOffTokens()`)
  rather than when the usage job that triggered it finishes — which is the GET
  that follows the refresh, seconds later; `flushPendingTokens()` loops, so the
  second half of a double rotation (the usage poll is allowed to refresh twice,
  and the worker re-publishes the instant the slot is freed) is not dropped; and
  the shutdown flush sits *after* the "Shutting down…" delay and immediately
  before `hwPowerOff()`, so the 400 ms the banner is on screen — with the device
  still polling — is covered too. What remains is a refresh still in flight when
  the key is held, which no local code can see the far side of.

- **The WiFi setup screen drew its text from the wrong baseline.** `setCursor()`
  takes a *baseline* (`ScaledCanvas`, hw/display.h), but every rect-relative label
  — the Back / DEL / Connect buttons, the group tabs, the SSID list rows, the
  character cells — was positioned as if it were the top of a 10-px text box
  (`r.y + (r.h - 10) / 2`), so each one sat about half a line above the rect it
  belonged to. Worst of all the password field, whose masked passphrase was drawn
  *above* its box rather than inside it. All of them are centred now, from the
  font's own metrics (`labelBaseline()`), which also fixes the cells' centring:
  they assumed a 6-logical-px glyph, and `M`/`W`/digits/symbols, being wider, sat
  left of centre. `Select WiFi` was clipped too: baselined at `SAFE_T`, the tops
  of `l`, `f` and `t` landed 5 physical px above the canvas (`TITLE_Y`).

- **A hand-placed line on the WiFi setup screen could silently wrap onto the line
  below it.** `lvglDrawText` passes `HW_CANVAS_W - x` as the label width, so a
  string wider than the space it is drawn into breaks, and the second half is
  drawn one line height lower — on top of whatever is there. On the boot
  "Connecting…" screen `Tap to choose another network` measured 357 px against
  352 px of area, and its last word was drawn over `Set from a PC instead:`. The
  text now fits (291 px), the line step is 14 logical px rather than 12 (a 13-px
  line box at 12 px of pitch overlapped by 2 physical px), and the rasteriser
  takes a `nowrap` flag — set for the whole setup screen, cleared by
  `uiBeginFrame()` — so the next over-long string clips at the panel edge instead
  of landing on its neighbour. That matters most for the SSIDs, which are 32
  bytes of someone else's choosing: the list truncates them to its column (`..`)
  rather than letting one run into the rssi.

- **The WiFi setup screen's character cells butted against each other.** The grid
  used one constant as both the cell width and the column pitch, so the eight
  20-px cells touched and a row read as a single rounded bar with notches down it
  — the four rows have had a `GAP` between them all along. Width and pitch are
  now separate values (19-px cells on a 21-px pitch) and the block is centred in
  the safe width, 8 × 19 + 7 × 2 = 166 of 168, where it used to start 2 px in and
  stop 6 px short of the right edge.

- **The chimes no longer rattle: the PCM streams on its own task, not from
  `loop()`.** One chunk is 256 samples = 16 ms of audio, and a `loop()` iteration
  is `delay(16)` *plus* the UI/HTTP work — a full-frame render and QSPI push alone
  is 16–70 ms — so a loop-driven writer is always fractionally behind: the 90 ms
  DMA ring drained once per iteration, `auto_clear` filled the hole with zeros, and
  the note came out with a 1–15 ms dropout every 16–17 ms. That is the ~58 Hz rasp
  a phone recording of the `done` chime shows (990 Hz note, dropouts 7–47 dB deep,
  one 14.5 ms hole per render) and the sound that survived the earlier volume cut.
  The stream now runs on a 4 KB task at priority 3 (`src/voice/chime.cpp`):
  `chimePlay()` only arms a pattern and notifies the task, and the task's blocking
  `i2s_channel_write()` is paced by the DMA itself, so loop() jitter cannot reach
  the audio. Around it: the DMA ring grew to 8 × 240 frames (120 ms, a couple of
  KB more internal RAM), every pattern now opens with 20 ms of silence so the PA's
  transient lands before the first note instead of on it, and a write that fails —
  `audioPauseForScan()` now takes the channel away *before* disabling it — stops
  playback and mutes the amp rather than blocking on a disabled channel. The
  loop-side `chimeUpdate()` is gone.

  Verified on the device with `tools/chime_analyse.py`, in the 200 ms after each
  note's peak: the old firmware put 4 holes in the 990 Hz note (16.7 ms apart,
  −15 to −22 dB deep, one 9 ms wide); the new one puts **none** there (41 of 801
  samples more than 6 dB below the level around them → 0), and the note's envelope
  is the plain exponential it is synthesised to be.

## [0.3.0] - 2026-10-15

### Added

- **Wireless firmware update (OTA).** The build already had the two-slot
  partition table, but nothing to receive an image on it. `src/ota.{h,cpp}` now
  runs an ArduinoOTA server, so `pio run -e esp32-ota -t upload
  --upload-port <ip>` replaces the app over WiFi — LittleFS (config + the rotated
  OAuth tokens) is untouched, which is the whole point: unlike `uploadfs`, an OTA
  needs no `authorize.py` and cannot invalidate the device's token. The default
  env keeps using USB (`upload_protocol` only changes in `[env:esp32-ota]`).
  Because `ArduinoOTA::handle()` blocks `loop()` for the entire transfer, the
  pollers are paused for its duration (new `pollerPauseAll()`, host-tested) so
  the fetch worker cannot fight the push for the radio, the panel is painted from
  the progress callback (`Updating …%`), the radio is raised to `WIFI_PS_NONE`
  for the transfer only, and pending state — a refresh token that rotated
  mid-transfer — is flushed before the reboot. The progress repaint is throttled
  to one frame per percent: `onProgress` fires per ~1 KB chunk, so repainting
  every chunk meant ~1600 full-frame QSPI pushes per update. The receive loop
  also waits 10 s for the next chunk instead of the 1 s default — a weak link
  drops a segment, TCP backs off, the host blocks in `sendall`, and the default
  timeout aborted transfers that were still perfectly healthy.
- `ota_password` in `config.json` — **required**, at least 12 characters, or the
  OTA server does not start (an unauthenticated firmware-write endpoint on the
  LAN is not a default). espota gets the same secret via `OTA_AUTH`, which
  `tools/ota.sh` (also `--gen-password`) fills in from `config.json`.

### Fixed

- **A blocked host could stop every poller for hours.** `setHandshakeTimeout()`
  takes *seconds* (the core multiplies by 1000 and compares against `millis()`),
  so the 15000 passed by `http_client.cpp` asked for 4 h 10 m instead of 15 s.
  A host that accepts TCP but never completes the TLS handshake (a filtered or
  blackholed endpoint) therefore wedged the single fetch worker far beyond every
  other timeout, freezing the usage meter with no error shown. The cap is now a
  named `HANDSHAKE_TIMEOUT_S`.
- Every blocking phase of an HTTPS request is bounded and logged
  (`dns=… tls=… read=…`). DNS is resolved first with its own 8 s deadline —
  `lwip_getaddrinfo` (inside `client.connect(host, …)`) takes no timeout at all.
- A fetch that fails no longer retries every cycle: each poller backs its host
  off (1 min doubling, capped at 2 min for usage and 30 min for weather/moon/air).
- A worker stuck inside an SDK call that ignores the phase timeouts is now
  detected by its job age (4 min) and restarted, with the offending host paused,
  instead of silently freezing the whole poll loop forever.
- **Holding the middle (PWR) key no longer powers the board straight back off.**
  The key is the AXP `PWRON` input, so the press that switched the device on also
  latched the AXP long-press IRQ while the board was still booting, and `loop()`
  shut it down on its first pass — the screen flashed, then went black. `loop()`
  now consumes the IRQ the boot press produced and only acts on a fresh one. The
  AXP PWRON timers were retuned (ON 128 ms / OFF 10 s / IRQ 2.5 s) so a slow
  power-on hold is no longer hard-cut at 4 s.
- Releasing `Key1` during the boot WiFi connect no longer aborts it: on the 2.16
  boards `Key1` is the PWR key, and the setup screen treated its release as
  "choose another network" — which scanned (disconnecting the in-flight
  `WiFi.begin()`) instead.

### Changed

- **Wi-Fi power save is `MIN_MODEM` for good.** `MAX_MODEM` looked attractive
  for idle radio power, but the dozing radio loses TLS handshake packets: at the
  same spot minutes apart, MIN_MODEM gave handshakes of 2.2-4.4 s with all four
  pollers succeeding, while MAX_MODEM gave 4.5/11.7/31.7/30.7 s with every poll
  timing out. Fetching is this device's whole job and it is desk hardware.
- `wttr.in`/moon/air are fetched with one attempt per poll instead of two:
  retries now live in the scheduler's back-off, and the single job slot is
  released sooner.
- The 10 s diagnostic line carries the in-flight job, its age and the *worker's*
  own phase (`job=… age=… fbc=… host=…`, kept apart from the loop's breadcrumb,
  which re-rendering overwrites), so a stalled fetch says where it is stalled.
- **The poll schedule and failure policy moved out of `main.cpp` into
  `src/poller.{h,cpp}`** (timers, selection priority, exponential backoff, the
  wedge ladder). It is dependency-free, so it is now covered by
  `test/test_poller/` instead of only being readable; `main.cpp` keeps the actor
  side (restarting the fetch task) and the wiring.
- **The payload structs moved into `src/data_types.h`** (with `FetchJob`), so
  the UI layer, the pager and the header-only parsers no longer include the
  network client headers — and, through them, the OAuth token types. `apiFetch*`
  still live in the clients; only the data crossed over.
- **The generated Montserrat fonts moved from `src/ui/fonts/` to `fonts/`.**
  PlatformIO only auto-collects `src/`, so `tools/build_fonts.py` (a PRE
  `extra_scripts` hook) adds them back to the build; a repo-root `.ignore` keeps
  ~29k generated lines out of ripgrep/fd results.
- `AGENTS.md` was split: it keeps the build commands, the module map and the hard
  invariants, and the subsystem deep dives now live under `docs/` (linked from
  it) instead of inflating the file every agent session loads.

### Added

- **PC bridge.** `tools/opencode-plugin/` is an OpenCode V2 plugin that pushes
  agent activity to the device (`?state=running|waiting|done|failed`), and
  `tools/status-ping.sh` does the same by hand. Without it nothing ever drove
  the status server. The device now advertises `usage-monitor.local` over mDNS
  so the plugin does not need a DHCP IP. The status server gained a `waiting`
  state (OpenCode's `permission.asked`) rendered as a "Needs you" animation.
- **Completion chimes.** `src/voice/chime.*` synthesises three short PCM
  cues at boot (rising = done, falling = failed, double blip = needs you) and
  streams them through the existing ES8311 path. No raw file, so activating a
  chime never needs an `uploadfs` (which would erase the rotated tokens).
- **Trend page.** A fourth page plots rolling-window spend: current cost,
  burn rate (`$/h`), time-to-limit, a cumulative curve and per-poll bars, from
  the RAM-only ring in `src/usage_history.*`. Cost math is in
  `src/util/trend_util.h` (host-tested); `UsageData` now carries the
  `*MicroCents` fields.
- New `config.json` toggle: `chime`.
- **Status-endpoint HMAC auth.** The port-80 endpoint now requires an
  HMAC-SHA256 signature (`X-Sig` / `X-Ts`) over `"<state>|<unixSeconds>"`,
  verified in constant time against `status_key` from `config.json`, with a
  ±60 s replay window once NTP is up. Bad signatures get `401` and change
  nothing. Empty key = auth disabled (logged at boot). The plugin signs with
  `node:crypto`; `tools/status-ping.sh` signs too, and `tools/status_stub.py`
  is a local stand-in for testing.
- **Outbound TLS is now verified.** `http_client.cpp` no longer calls
  `setInsecure()`; it validates the chain against the ESP-IDF CA bundle, so an
  active MitM on the LAN can no longer impersonate `opencode.ai` and steal the
  OAuth tokens. Adds ~70 KB of flash. To keep certificate-date checking working,
  the system clock is now seeded from the PCF85063 at boot
  (`clockSyncRestoreFromRtc()`) and the poll schedule is gated on
  `clockSyncValid()`.
- `tools/check-hosts.sh` — reads the CA bundle back out of the built firmware
  and checks that every host the device talks to still chains to a bundled
  anchor, so a CA switch shows up as a failed check instead of a silently STALE
  panel. Exits non-zero when a firmware update is needed.

- Repository governance: `LICENSE` (MIT), `CONTRIBUTING.md`, issue/PR templates,
  firmware version string (`src/version.h`) printed in the boot log.
- Configurable network poll periods in `data/config.json`
  (`poll_usage_s`, `poll_usage_idle_s`, `poll_weather_s`, `poll_air_s`,
  `poll_moon_s`) with an idle back-off for the usage meter.
- Anti-aliased text. `src/ui/lvgl_text.*` uses LVGL as an offscreen
  `lv_canvas` rasteriser over the existing framebuffer, so all text — the cards,
  the WiFi setup screen, the shutdown banner and the `die()` report — is 4bpp
  Montserrat smooth instead of jagged 1-bit u8g2 glyphs. Layout, shapes,
  animations and the pager are unchanged.
- Ship our own Montserrat builds (`fonts/`, via `lv_font_conv`) so the
  glyphs the UI actually needs are present: LVGL's built-ins only cover ASCII +
  `°` + `•`, which left the air card's `µg/m³` rendering as garbage. Dropping
  their FontAwesome glyphs also keeps the font data about half the size.
- `tools/frame_dump.py`: rebuild the `-DFRAME_DUMP` screen walk as PNGs for
  host-side layout checks.

### Removed

- **The 555 easter egg.** `src/easter_egg.*` and `data/555_audio.raw` are gone;
  nothing plays on a shake any more. The "Thinking…" animation keeps the 555
  artwork.
- **All IMU/gesture handling.** `src/gestures.*`, `src/hw/imu.*` and
  `src/util/gesture_util.h` are gone, the QMI8658 is no longer initialised, and
  the `imu_gestures` config toggle is dropped. Face-down blanking was the only
  path that could blank the panel while the firmware kept running, and a false
  positive (`hwDisplayBrightnessRaw(0)` with touch/key disabled) was
  indistinguishable from a dead device — the panel is now only ever dimmed.
  Navigation is touch + Key1; `EV_SHAKE`/double-tap/pickup/rotate are gone too.

### Changed

- Display: replace dirty-region pushes with state-driven, full-frame pushes.
  `uiFrame()` now re-renders only when the visible UI state actually changes
  (`uiFrameKey()`), and `hwDisplayPush()` always blits the whole letterbox
  window in one QSPI transaction. This removes the dirty-rect shadow, whose
  desync produced accumulating artefacts when swiping between pages. (An 80 MHz
  QSPI clock was tried and reverted: it intermittently wedges the bus on this
  CO5300, so the default 40 MHz is kept.)
- WiFi: max modem sleep (`WIFI_PS_MAX_MODEM`) and slower weather/air/moon poll
  periods (30 min / 60 min / 12 h) to cut radio wake-ups and heat.
- Add `lvgl/lvgl` 8.4.0 and configure it as a text rasteriser only
  (`include/lv_conf.h`); the host `native` env ignores it (`lib_ignore`).
- Text now covers the WiFi setup screen, the shutdown banner and the `die()`
  report as well: `ScaledCanvas`'s `setFont`/`setCursor`/`print`/`printf` are
  LVGL-based, and `lvglTextInit()` moved into `hwDisplayInit()`. The big display
  font is 56 px (the clock/temperature).
- Docs: correct the `src/ui/` / `usage_display.h` project-structure entries and
  the test-coverage notes in `README.md` / `AGENTS.md`.
- Pin all PlatformIO library dependencies to exact versions for reproducible
  builds, and add an `.editorconfig`.

### Fixed

- WiFi setup screen was drawn but never pushed to the panel: `uiFrame()` returned
  before `hwDisplayPush()`, so the boot splash stayed on screen for the whole
  connect/scan phase (indefinitely if the saved network was unreachable).

### Testing

- Expand the host unit tests with parser boundary/robustness cases (truncated
  JSON, non-object meters, numeric vs string fields, over-long fields).

### Removed

- `compile_commands.json` is no longer tracked (build artifact).
- `src/util/dirty_rect.h` and its host tests (dirty-region diffing removed).
- The `U8g2` dependency (its last users — the WiFi setup screen, the shutdown
  banner and `die()` — now render through LVGL).

## [0.1.0] - 2026-10-09

Initial tracked baseline: three-page UI (Weather / Usage / Clock) on the Waveshare
ESP32-S3-Touch-AMOLED-2.16, OAuth device flow, WiFi setup UI, dirty-region display
pushes, and host unit tests for the pure helpers and parsers.

[Unreleased]: https://github.com/ahsar/esp32-usage-monitor/compare/v0.7.0...HEAD
[0.7.0]: https://github.com/ahsar/esp32-usage-monitor/compare/v0.3.0...v0.7.0
[0.6.0]: https://github.com/ahsar/esp32-usage-monitor/releases/tag/v0.6.0
[0.5.0]: https://github.com/ahsar/esp32-usage-monitor/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/ahsar/esp32-usage-monitor/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/ahsar/esp32-usage-monitor/releases/tag/v0.3.0
[0.1.0]: https://github.com/ahsar/esp32-usage-monitor/releases/tag/v0.1.0
