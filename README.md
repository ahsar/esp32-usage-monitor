# ESP32-S3 Usage Monitor

[![CI](https://github.com/ahsar/esp32-usage-monitor/actions/workflows/ci.yml/badge.svg)](https://github.com/ahsar/esp32-usage-monitor/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/ahsar/esp32-usage-monitor)](https://github.com/ahsar/esp32-usage-monitor/releases/latest)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

A desk display for [OpenCode](https://opencode.ai) usage on a Waveshare
ESP32-S3-Touch-AMOLED-2.16: your rolling token spend, a trend view, the weather
and a clock — and the panel reacts while the agent is working.

<p align="center">
  <img src="docs/screens/usage.png" width="300" alt="Usage page with the 5-hour, weekly and monthly meters">
</p>

Seven pages (Weather · Usage · Trend · Clock · Settings · Notice · Health) driven
by touch or key, six weather cards, an OpenCode status bridge with chimes, a Trend
page with 5-hour detail and a seven-day spend view, a Notice page for what the PC
pushes (the next meeting, a finished deploy, …), and a Health page for the
device's own link, memory and fetch timings.

## Screens

<p align="center">
  <img src="docs/screens/weather-now.png" width="200" alt="Weather page, Now card">
  <img src="docs/screens/usage.png" width="200" alt="Usage page">
  <img src="docs/screens/trend.png" width="200" alt="Trend page, 5H view">
  <img src="docs/screens/clock.png" width="200" alt="Clock page">
  <br>
  <sub><b>Weather</b> (Now card) &nbsp;·&nbsp; <b>Usage</b> &nbsp;·&nbsp; <b>Trend 5H</b> &nbsp;·&nbsp; <b>Clock</b></sub>
</p>

<p align="center">
  <img src="docs/screens/trend-7d.png" width="200" alt="Trend page, 7D view">
  <img src="docs/screens/settings.png" width="200" alt="Settings page">
  <br>
  <sub><b>Trend 7D</b> &nbsp;·&nbsp; <b>Settings</b></sub>
  <br>
  <sub>(<b>Notice</b> and <b>Health</b> are not pictured)</sub>
</p>

The Weather page holds six vertical cards — swipe up/down to move between them:

<p align="center">
  <img src="docs/screens/weather-now.png" width="200" alt="Weather card: Now">
  <img src="docs/screens/weather-forecast.png" width="200" alt="Weather card: Forecast">
  <img src="docs/screens/weather-sun.png" width="200" alt="Weather card: Sun">
  <br>
  <img src="docs/screens/weather-air.png" width="200" alt="Weather card: Air">
  <img src="docs/screens/weather-moon.png" width="200" alt="Weather card: Moon">
  <img src="docs/screens/weather-moonset.png" width="200" alt="Weather card: Moonrise and Moonset">
  <br>
  <sub><b>Now</b> &nbsp;·&nbsp; <b>Forecast</b> &nbsp;·&nbsp; <b>Sun</b> &nbsp;·&nbsp; <b>Air</b> &nbsp;·&nbsp; <b>Moon</b> &nbsp;·&nbsp; <b>Moonrise</b></sub>
</p>

The bottom dot row marks the current page and the right-hand dot column the
current weather card or Trend range. These are real captures from the device — see
[Notes](#notes) for how to regenerate them.

## Features

- **Seven horizontal pages** — Weather ↔ Usage ↔ Trend ↔ Clock ↔ Settings ↔
  Notice ↔ Health: swipe, tap or press Key1.
- **Six weather cards** — Now → Forecast → Sun → Air → Moon → Moonrise/Moonset.
  The forecast is three days of hi/lo + rain chance from Open-Meteo.
- **Usage meters** — 5-hour rolling / weekly / monthly, each with a spend figure
  (`$3.20/$10.00`) and a reset countdown; the bars go green, yellow above 30% and
  red above 60%. The 5-hour row says **OVER** when the current rate projects past
  the limit before the reset; week/month say it when spend is more than ten points
  above the even-burn line for the elapsed part of their window. Crossing 80% /
  100% plays a cue once per window. The title bar shows how old the numbers are
  (`12m old`) when they have gone stale, and a tap on that strip refreshes the
  page's data immediately. When the OAuth token needs re-authorising the page
  says so — and how — instead of drawing bars that look like a fetch in flight.
- **Trend page** — tap or swipe vertically for **5H / 7D**. The 5H view keeps the
  rolling spend, `$/h` burn rate, time-to-limit, cumulative curve and per-poll
  bars; the 7D view shows seven local-day spend bars, total, daily average and
  observed-day count. Offline days stay empty instead of pretending to be `$0`;
  the first baseline and intervals crossing midnight are marked partial.
  `/trend.txt` preserves the 5H ring and `/usage-day.txt` preserves the seven
  daily aggregates across OTA, reboot and power-off.
- **Settings page** — adjust awake brightness, chime on/off, volume and the
  opt-in session-edge chime directly on the panel. Numeric rows use the left/right
  half as `-` / `+`; boolean rows toggle. Changes use the same `/settings.json`
  override store as the PC tools, apply immediately and need no `uploadfs`.
- **Notice page** — one line pushed from the PC over the same signed channel
  (`tools/status-notice.sh`): a meeting countdown, a deploy, anything. It carries
  a mandatory TTL, so a notice can never sit on the panel pretending to be current.
- **Status bridge** — an OpenCode plugin drives the device over HTTP: a
  "Thinking…" card while the agent works, "Needs you" plus an attention beep when
  it asks for permission, and a two-beep / low-beep cue when a session succeeds or
  fails. The cards carry context too — the project, the tool and the elapsed time
  while it works, and what it is actually asking for when it needs you. With
  several OpenCode windows open there is **one card per session** (swipe or tap to
  step through them) instead of one merged screen, and only "Needs you" keeps the
  panel: a working agent hands it back after a few seconds with `2 running` in the
  title bar, so the weather and the meter stay visible all day.
- **Health page** — the device's own state on the panel: WiFi rssi, uptime, free
  heap (internal / PSRAM), the outcome and age of the last fetch and its DNS/TLS
  timings, and the firmware version. All of it used to need a USB cable.
- **Chimes** are synthesised at boot on the ES8311 codec — nothing to upload. Soft
  struck notes rather than beeps, with a loudness (`volume`) you can set live.
- **Remote settings** — chime (and its volume), brightness and the whole location
  (place, coordinates, timezone, air station) are changeable over the status
  endpoint with `tools/status-settings.sh`; the four everyday controls also live
  on the Settings page. Neither path rewrites `config.json` or needs `uploadfs`.
- **OAuth device flow** — authorise once with `tools/authorize.py`; the refresh
  token rotates automatically and is persisted to LittleFS.
- **WiFi setup UI** on first boot — scan, pick a network, type the password with
  the touch keyboard or the two keys. Re-picking the network the device already
  has a passphrase for prefills it, so reconnecting is one tap — and the whole
  passphrase can be typed on a PC instead and sent over the device channel
  (`tools/wifi-setup.sh`), which needs no cable and no `uploadfs`.
- **Glanceable power** — 30 s without input dims the panel to 50/255 and any
  touch, key or status event wakes it. The panel is never blanked, and a frame is
  re-rendered and pushed only when something on it actually changes.

## Hardware

- **Board**: Waveshare ESP32-S3-Touch-AMOLED-2.16 — ESP32-S3, 8 MB PSRAM,
  16 MB flash (an 8 MB partition table: two 3 MB OTA app slots + ~2 MB LittleFS)
- **Display**: 480×480 rounded-square AMOLED (CO5300, QSPI). The UI is authored
  on a 184×224 logical grid, rasterised at 2× and blitted as a 368×448 canvas
  centred in the panel
- **Touch**: CST9220 · **RTC**: PCF85063 · **PMU**: AXP2101
- **Audio**: ES8311 codec + PA (chimes)
- **Keys**: Key1 (middle, PWR), Key2 (left, IO18), BOOT (right)

The current build targets the 2.16 board (`-DBOARD_WAVESHARE_ESP32S3_TOUCH_AMOLED_2_16`
in `platformio.ini`); pin maps for the ESP32-S3 AMOLED 1.8 and 1.75c and the
ESP32-C6 AMOLED 2.16 live in `src/boards/`, though only the 2.16 is wired into
the build today.

## Quick start

1. Install [PlatformIO](https://platformio.org/) and clone the repository:

   ```bash
   git clone https://github.com/ahsar/esp32-usage-monitor.git
   cd esp32-usage-monitor
   ```

2. Create your config and fill in `workspace_id`:

   ```bash
   cp data/config.json.example data/config.json
   ```

3. Authorise the device (OAuth device flow) and flash it:

   ```bash
   python3 tools/authorize.py
   pio run -e esp32-usage-monitor -t upload -t uploadfs
   ```

4. On first boot the device opens the WiFi setup UI; after that it goes straight
   to the desktop and syncs the clock over NTP.

### Configuration

`data/config.json` (gitignored — it holds credentials):

```json
{
  "workspace_id": "wrk_XXXXXXXXXXXXXXXXXXXXXXXX",
  "refresh_token": "",
  "org_id": "",
  "waqi_token": "",
  "status_key": "",
  "ota_password": "",

  "place": "Beijing",
  "lat": 39.9042,
  "lon": 116.4074,
  "tz_offset_min": 480,
  "waqi_station": "@3303",
  "air_label": "",

  "poll_usage_s": 60,
  "poll_usage_idle_s": 180,
  "poll_weather_s": 1800,
  "poll_forecast_s": 10800,
  "poll_air_s": 3600,
  "poll_moon_s": 43200,

  "chime": true
}
```

| Field | Default | Description |
|---|---|---|
| `workspace_id` | — | **Required.** Your workspace / org id (starts with `wrk_`) |
| `refresh_token` | — | Written by `tools/authorize.py`; do not fill in by hand |
| `org_id` | — | Written by the authoriser; falls back to `workspace_id` when empty |
| `waqi_token` | — | Optional [aqicn.org](https://aqicn.org/data-platform/token/) token; enables the Air card |
| `status_key` | — | Shared secret for the status endpoint (HMAC-SHA256). **Empty disables its auth** |
| `ota_password` | — | **Required (≥ 12 chars)** for the wireless update endpoint; empty/short disables OTA |
| `place` | `Beijing` | City shown in the status bar and queried on wttr.in (spaces are URL-encoded) |
| `lat` / `lon` | `39.9042` / `116.4074` | Coordinates the moonrise/moonset are computed for (MET Norway) |
| `tz_offset_min` | `480` | Minutes east of UTC (`480` = UTC+8, `-300` = UTC−5). Drives NTP and the RTC's wall time |
| `waqi_station` | `@3303` | aqicn.org station id the Air card reads |
| `air_label` | `place` | Air card subtitle (the monitoring station); empty = use `place` |
| `poll_usage_s` | `60` | Usage poll period (seconds) |
| `poll_usage_idle_s` | `180` | Usage poll period while the device has been untouched for 30 s |
| `poll_weather_s` | `1800` | Weather poll period |
| `poll_forecast_s` | `10800` | Three-day forecast poll period (Open-Meteo) |
| `poll_air_s` | `3600` | Air-quality poll period |
| `poll_moon_s` | `43200` | Moon poll period |
| `chime` | `true` | Play a chime when the agent finishes or needs you |
| `chime_edges` | `false` | Also ring on every other session edge (a start, and a completion that leaves another window running) |
| `ble_status` | `true` | Also serve the status/settings channel over BLE, as a fallback for a host the LAN cannot reach |

Numeric values are validated: a non-numeric or out-of-range `lat`/`lon`/`tz_offset_min`
or poll period is ignored (the default is kept) and the reason is printed as a
`config:` line on the serial console. The same range table (`src/util/config_limits.h`)
backs the settings channel, so `config.json` and `?lat=…` cannot disagree about
what is valid — in particular a zero poll period is rejected rather than turning
the fetch queue into a busy loop.

The location block is optional: leave it out and the device keeps the defaults
above. Changing `tz_offset_min` needs a note of its own — the PCF85063 stores
*local* wall time, so the first boot after the change reads the old offset's time
with the new offset and can be off by the difference until NTP answers (the
firmware retries every 5 s until it does, then hourly).

Most of these can also be changed without touching this file at all: see
[Tuning it over HTTP](#tuning-it-over-http), which writes them to
`/settings.json` on the device (layered over this file) instead.

### Authorisation (OAuth device flow)

```bash
python3 tools/authorize.py          # open the printed URL, sign in, confirm the code
python3 tools/authorize.py --check  # refresh and print the current usage (device must be off)
```

The script writes `refresh_token` / `org_id` back into `data/config.json`.

> **⚠️ Token lifecycle**
> The refresh token is **single-use** and rotates on every refresh; reusing an old
> one revokes the whole token family (and you must re-authorise). After the first
> boot the device takes ownership and saves the rotated token to LittleFS
> `/tokens.json`.
>
> - `pio run -t upload` (firmware only) is **safe** — it does not touch the filesystem.
> - `pio run -t uploadfs` **erases** LittleFS (including `/tokens.json`), so the device
>   falls back to the possibly stale token in `config.json`. **Always run
>   `python3 tools/authorize.py` right before an `uploadfs`.** A second `uploadfs`
>   of an unchanged config is the case that breaks, so the target refuses to run
>   while `config.json` still holds the token it already pushed
>   (`tools/uploadfs_guard.py`); override with `ESP32_ALLOW_STALE_TOKEN=1` if you
>   really mean it.
> - Do **not** run `python3 tools/authorize.py --check` while the device is live — it
>   rotates the token and invalidates the device's copy.

## Build & upload

```bash
# compile
pio run -e esp32-usage-monitor

# upload firmware
pio run -e esp32-usage-monitor -t upload

# upload filesystem (config.json)
pio run -e esp32-usage-monitor -t uploadfs

# upload both
pio run -e esp32-usage-monitor -t upload -t uploadfs
```

### Black panel right after a USB upload

A `-t upload` that leaves the screen completely black **is not a crash**: the panel
was never initialised because the chip is parked in the ROM **download mode**,
waiting to be flashed again. `pio run -t upload` ends with esptool's
`--after hard_reset`, and on this board that USB-JTAG control-line reset does not
always take — the same board quirk that makes "opening the serial port" a no-op
(`tools/serial_capture.py`). The tell is that nothing is running at all: the USB
port still enumerates but prints nothing, BLE is not advertising, and
`usage-monitor.local` / the last known IP do not answer.

Do **not** reflash. Cut the power and let it come back up: the 2.16 has no RESET
key, so hold `PWR` for 10 s (the AXP's own PWRON power-off, which works even with
no firmware running) and tap it once — or reset into run mode from the PC:

```bash
tools/serial_capture.py /dev/cu.usbmodem1101 20 --reset-run
```

`--reset-run` pulls EN low with IO0 high (a reset that boots the app) and prints
the boot log, which is also the quickest way to confirm the firmware is healthy:
`hwInit OK`, `chime: pattern …`, `diag: ip=…`. `--jtag-reset` is the opposite —
it parks the chip in download mode on purpose, so it is the one flag *not* to use
here.

### Hand-flashing with `esptool`: leave the image headers alone

`pio run -t upload` passes no flash parameters because they are already baked into
each image. If you flash by hand instead (recovery, or a machine without
PlatformIO), **omit `--flash_mode` / `--flash_freq` / `--flash_size`** and let
esptool's default `keep` stand. esptool rewrites the 4-byte image header of every
file it writes, and the two images disagree: `bootloader.bin` is built with
`spi_mode = DIO` (header byte 2 = `0x02`), `firmware.bin` with `QIO` (`0x00`).
Forcing `--flash_mode qio` therefore patches the *bootloader's* header to QIO,
which this board cannot boot from: the ROM starts in `mode:QIO`, the second-stage
bootloader never finishes loading, and the chip resets every ~2.5 s with
`rst:0x7 (TG0WDT_SYS_RST)` — printing the ROM banner (`load:0x3fce2820,len:0x1188`)
and then nothing at all, not even the app's `ESP32 Usage Monitor fw …` line. It
looks like a firmware crash; it is a flash header.

```bash
# no --flash_mode/-freq/-size: keep the headers the build produced
esptool.py --chip esp32s3 -p /dev/cu.usbmodem1101 -b 460800 \
    write_flash -z \
    0x0     .pio/build/esp32-usage-monitor/bootloader.bin \
    0x8000  .pio/build/esp32-usage-monitor/partitions.bin \
    0xe000  ~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin \
    0x10000 .pio/build/esp32-usage-monitor/firmware.bin
```

Then `verify_flash` the same four regions — a header clobbered by the write shows
up as a `digest mismatch` on exactly the image whose `spi_mode` differed. These
four regions end at `0x239860`, well below LittleFS (`0x610000`), so the rotated
tokens survive and no `authorize.py` is needed. The flash still ends parked in
download mode (see above), so press `PWR` for 10 s and tap it once to power-cycle
into the app.

### Pre-built releases

Tagged [GitHub Releases](https://github.com/ahsar/esp32-usage-monitor/releases)
attach ready-to-flash ESP32-S3 binaries (plus `SHA256SUMS.txt`) so existing
devices can upgrade or recover without installing PlatformIO:

- **`esp32-usage-monitor-<tag>-app.bin`** — app-only image for OTA (`espota.py`)
  or USB flashing at `0x10000`.
- **`esp32-usage-monitor-<tag>-factory.bin`** — merged single-file image
  (`bootloader` + `partitions` + `boot_app0` + `app`) for USB flashing at `0x0`.
  LittleFS (`0x610000`) is intentionally excluded so existing `config.json` and
  rotated `/tokens.json` are preserved; first-time setup still needs
  `data/config.json` uploaded via `uploadfs`.

```bash
# single-file USB flash (omit --flash_mode/-freq/-size to keep image headers)
esptool.py --chip esp32s3 -p /dev/cu.usbmodem1101 -b 460800 \
    write_flash -z 0x0 esp32-usage-monitor-<tag>-factory.bin
```

### Wireless update (OTA)

The partition table has two 3 MB app slots (see [Hardware](#hardware)), so
firmware can be pushed over WiFi once the device is running this build. Only the
*app* is replaced — LittleFS is untouched, so an OTA keeps `config.json` and the
rotated OAuth tokens (no `authorize.py`, no re-auth).

```bash
# enable the WiFi path once over USB (no filesystem change → tokens survive)
pio run -e esp32-usage-monitor -t upload

# from then on, over the air
tools/ota.sh 192.168.1.42
```

`tools/ota.sh` reads `ota_password` from `data/config.json`, hands it to espota
and retries (the transfer is link-bound). `pio run -e esp32-ota -t upload
--upload-port <ip>` works too, but then espota needs the same secret in the
`OTA_AUTH` environment variable. The default env keeps using USB on purpose. The
IP is in the boot log (`diag: ip=…`) and the device also answers to
`usage-monitor.local`. While a transfer runs the panel shows `Updating …%` and
polling is paused; on success the device reboots into the new slot by itself.

The endpoint is **password-only**: `ota_password` must be at least 12 characters
or the device does not start the OTA server at all (`ota: DISABLED …` in the boot
log). A generated secret is 32 characters:

```bash
tools/ota.sh --gen-password   # writes data/config.json, then uploadfs as printed
```

The first `-e esp32-ota` run compiles into its own build directory
(`.pio/build/esp32-ota`), so it takes a full build before the upload starts — not
a hang. The transfer itself is the slow part: espota acks every 1 KB chunk, so
Nagle + delayed-ACK caps it around 20 KB/s on a quiet link (~80 s) and packet
loss drags it down much further (measured: 5 KB/s and a 5-minute transfer over a
link losing 24% of its packets). A failed transfer is safe (see below) — just run
the command again.

Only the app can go over the air: the filesystem and the partition table still
need USB (`-t uploadfs` cannot be combined with `esp32-ota`).

espota takes the password as a command-line argument, so it is briefly visible in
the local process list — a detail of PlatformIO's espota integration, not of the
device.

A failed transfer changes nothing — the running app stays in flash and polling
resumes (the log says `ota: FAILED (…)`). There is no automatic rollback, so an
image that crashes on boot has to be recovered over USB.

### macOS arm64 note

PlatformIO's `tool-mklittlefs` package ships an x86_64-only binary, so `uploadfs`
fails with `mklittlefs: Bad CPU type in executable`. Download the
`aarch64-apple-darwin-*.tar.gz` asset from
<https://github.com/jason2866/mklittlefs/releases> and replace
`~/.platformio/packages/tool-mklittlefs@3.2.0/mklittlefs`.

## Using it

- **WiFi setup (first boot).** The device scans and lists networks; tap one to
  select it, or use the keys. With saved credentials it first gives the connect a
  30 s grace period — tap or press a key to skip straight to the network list.
  - **Key1 (middle)**: short press cycles the character, long press (600 ms)
    switches the character group (`abc` / `ABC` / `123` / symbols)
  - **Key2 (left)**: short press types the character, long press (800 ms)
    connects
  - The on-screen touch keyboard does the same thing directly. Selecting the
    network the device already has a passphrase for fills it in.
  - Better still, type the passphrase on a PC: `tools/wifi-setup.sh <ssid>
    <pass>` sends it over BLE (no cable, no network — the device has no IP yet)
    and the panel shows the connect as it happens. `tools/wifi-setup.sh
    --forget` clears the credentials and brings the setup screen back.
- **Pages.** Swipe left/right (or tap) to move between Weather / Usage / Trend /
  Clock / Notice / Health. On the Weather page, swipe up/down for the six cards.
- **Agent cards.** While an OpenCode session is live the panel shows one card per
  session; swipe left/right, tap, or use the side keys to step through them.
- **Refresh now.** Tap the title bar (the strip above the divider) to poll the
  visible page's data immediately instead of waiting for its interval; the Usage
  page's title bar also shows how old its numbers are.
- **Key1** cycles pages; while an OpenCode session is live it dismisses the
  agent cards, and (with them down) brings them back.
- **Power key** (middle, the AXP `PWRON` input): tap to power on, hold ~2.5 s to
  shut down. The press that switched the device on is ignored, so holding the key
  a moment too long will not power it straight back off.

## Status bridge (OpenCode → device)

The device runs a small HTTP server on port 80 (advertised over mDNS as
`usage-monitor.local`); `tools/opencode-plugin/` is its client and pushes the
agent's state:

| OpenCode V2 event | Request | Device |
|---|---|---|
| `session.execution.started` | `?agent=1&state=running&session=…&repo=…&tool=…` | "Thinking…" card for a few seconds, then `running` in the title bar |
| `permission.asked` / `question.asked` | `?agent=1&state=waiting&session=…&repo=…&note=…` | "Needs you" + what it is asking for + attention beep, until dismissed |
| `session.execution.succeeded` / `interrupted` | `?agent=1&state=done&session=…` | rising two-beep cue (+ `esp32 done` if others keep running) |
| `session.execution.failed` | `?agent=1&state=failed&session=…` | low beep |

`session=` is what makes several windows work: the device keys a small table by it
and shows one card per live session (see
[`docs/pc-bridge.md`](docs/pc-bridge.md) and
[`docs/ui-navigation.md`](docs/ui-navigation.md)).

Every request is signed with `HMAC-SHA256(status_key, "<payload>|<unixSeconds>")`
in `X-Sig` / `X-Ts` — the whole query for the `agent=` form, just the state word
for a bare `?state=`; a bad or missing signature gets `401` and changes nothing,
and a ±60 s window blocks replays. The context travels in the signed query on
purpose: the animation screen is the one place remote text is drawn, and it must
not be possible to edit it into a captured ping. See
[`tools/opencode-plugin/README.md`](tools/opencode-plugin/README.md) for setup,
and `tools/status-ping.sh` to drive the endpoint by hand.

The same channel is also served over BLE, for a host the LAN cannot reach (VLAN
boundaries, a network that blocks mDNS, an AP that carries nothing). The plugin
tries the LAN first and falls back to it; `tools/ble-bridge.py` is the PC end. It
needs **no pairing** — the HMAC is what authorises a request, not the link — and no
configuration. See [docs/pc-bridge.md](docs/pc-bridge.md#the-same-channel-over-ble-when-the-lan-cannot-carry-it).

> BLE only carries what the host initiates (state + settings). The device's own
> usage/weather/moon/air fetches go to the internet and still need WiFi.

### Tuning it over HTTP

The same server carries a small settings channel, so the knobs you would
otherwise edit into `data/config.json` — and `uploadfs`, which erases the device's
rotated OAuth token — can be changed from the couch instead:

```bash
tools/status-settings.sh                     # what is overridden right now
tools/status-settings.sh chime=0 brightness=3
tools/status-settings.sh place=Shanghai lat=31.2304 lon=121.4737
tools/status-settings.sh place=              # clear it: back to config.json
```

| Key | Value |
|---|---|
| `chime` | `0` / `1` |
| `chime_edges` | `0` / `1` — also ring on every other session edge: a start, and a completion that leaves another window running (default `0`: working is the ambient state) |
| `volume` | `0`–`5` chime loudness (the default is `3`; `chime=0` is off, not `volume=0`) |
| `brightness` | `1`–`4` (the awake panel level; `0` is the idle-dim level) |
| `place` | city for wttr.in and the status bar |
| `lat`, `lon` | moonrise/moonset coordinates (set together) |
| `tz_offset_min` | minutes east of UTC (resyncs NTP + the RTC) |
| `waqi_station` | aqicn.org station id |
| `air_label` | Air card subtitle |

They are stored in `/settings.json` on the device and layered over `config.json`,
so a reboot keeps them and clearing one restores the configured value; the same
signature as the state pings applies (over the raw query string), and with no
`status_key` the device refuses settings outright rather than accepting an
unauthenticated write. See [docs/pc-bridge.md](docs/pc-bridge.md#settings-over-the-same-endpoint).

### WiFi credentials from a PC

The same channel carries the WiFi passphrase, which is the one thing on this
device that is genuinely painful to type: the setup screen is a 4×32 character
grid. `tools/wifi-setup.sh` takes it from a real keyboard instead, over BLE —
which needs no cable and no network, because the device it is provisioning has no
IP address yet:

```bash
tools/wifi-setup.sh Home 'hunter2'   # join that network (and keep it)
tools/wifi-setup.sh --forget         # clear it; back to the setup screen
```

The credentials reach NVS only once the association actually succeeds, so a typo
cannot replace a working network, and the panel shows the connect as it happens.
Requires `status_key` (as settings do) and `bleak` for the BLE leg. It is not a
replacement for the setup screen — that stays the path that works with no PC at
all. See
[docs/pc-bridge.md](docs/pc-bridge.md#wifi-credentials-over-the-same-channel).

## Project layout

```
├── data/
│   ├── config.json          # runtime config (gitignored)
│   └── config.json.example  # config template
├── src/
│   ├── main.cpp             # setup/loop, UI frame gate, idle/dim, wiring
│   ├── poller.cpp/h         # poll schedule + backoff + wedge ladder (tested)
│   ├── data_types.h         # shared payload structs + FetchJob
│   ├── ui_compose.cpp/h     # picks the page/cards to draw for the pager state
│   ├── ui_model.h           # neutral UiPage / UiWeatherCard enums + UiEnv
│   ├── pager.cpp/h          # page/card gesture + animation state machine
│   ├── status_channel.cpp/h # device channel: HMAC auth, state machine, settings, wifi
│   ├── status_server.cpp/h  # HTTP transport for that channel (port 80)
│   ├── ble_status.cpp/h     # the same channel over a BLE GATT service
│   ├── clock_sync.cpp/h     # NTP bootstrap + RTC resync scheduling
│   ├── usage_history.cpp/h  # RAM ring of spend samples (Trend 5H)
│   ├── trend_store.cpp/h    # persists that ring to /trend.txt (reboot-safe)
│   ├── usage_day.cpp/h      # seven local-day spend aggregates (Trend 7D)
│   ├── usage_day_store.cpp/h# persists them to /usage-day.txt
│   ├── storage.cpp/h        # LittleFS mount helper
│   ├── config.h             # AppConfig + LittleFS JSON loader
│   ├── token_store.cpp/h    # OAuth tokens persisted to LittleFS
│   ├── settings_store.cpp/h # runtime overrides persisted to /settings.json
│   ├── http_client.cpp/h    # shared blocking HTTPS helper
│   ├── fetch_task.cpp/h     # background fetch worker (job/result queues)
│   ├── api_client.cpp       # OpenCode console REST client
│   ├── weather_client.cpp/h # weather / forecast / moon / air quality
│   ├── wifi_setup.cpp/h     # WiFi setup UI (the fallback when there is no PC)
│   ├── frame_dump.cpp/h     # -DFRAME_DUMP screen walker (screenshot tool)
│   ├── diag.cpp/h           # boot/fetch freeze diagnostics
│   ├── usage_display.h      # public UI drawing API
│   ├── ui/                  # cards, trend, settings, health, primitives, icons, theme
│   ├── parse/               # header-only parsers (usage/weather/forecast/moon/air/
│   │                        #   settings, agent context + sessions, notices)
│   ├── util/                # dependency-free helpers (host-unit-tested)
│   ├── voice/               # I2S audio (ES8311, chimes)
│   ├── boards/              # per-board pin definitions
│   └── hw/                  # display, input, power, rtc, expander, net
├── fonts/                   # own Montserrat builds (lv_font_ui_*.c, generated)
├── docs/                    # subsystem deep dives (linked from AGENTS.md)
├── test/                    # host unit tests (pio test -e native)
├── tools/                   # PC-side scripts + the OpenCode plugin
└── platformio.ini           # PlatformIO config
```

## Tests

The pure helpers under `src/util/` (epoch/date parsing, weather-icon kind, moon
phase, AQI label, trend math, seven-day usage aggregation, the usage pace/alert
thresholds and the health formatting, `Interval`, the shared config/settings
ranges and Settings-page input geometry), the header-only
parsers under `src/parse/` (usage meters, wttr one-line, moon/air JSON, the
settings/WiFi/agent requests, the HTTP and BLE framings and the agent state
machine) and the poll scheduler in `src/poller.cpp` are free of Arduino and
hardware dependencies and covered by host unit tests — no hardware needed:

```bash
pio test -e native
```

CI runs that plus `pio run -e esp32-usage-monitor` on every push and PR.

## Notes

- `data/config.json` holds credentials and is gitignored; never commit it. After
  editing it, re-upload the filesystem (`-t uploadfs`) — but run
  `python3 tools/authorize.py` first, because that erase takes the device's
  rotated token with it. `tools/uploadfs_guard.py` stops the `uploadfs` if you
  forget.
- The screenshots above come from the device itself. Build with
  `PLATFORMIO_BUILD_FLAGS='-DFRAME_DUMP' pio run -e esp32-usage-monitor -t upload`,
  then `python3 tools/frame_dump.py /dev/cu.usbmodemXXXX docs/screens --reset-run`
  waits for USB re-enumeration, resets into the walk, and rebuilds each raw
  RGB565 frame as a PNG.
- Sources: weather from [wttr.in](https://wttr.in/Beijing) (the config `place`,
  Beijing by default), moon data from MET Norway (config `lat`/`lon`), air quality
  from [waqi](https://aqicn.org) (config `waqi_station`, the US Embassy monitoring
  station in Beijing by default).
- The design notes — token lifecycle, the fetch worker, display power, TLS trust
  anchors, text rendering — live in [`AGENTS.md`](AGENTS.md); the change history
  is in [`CHANGELOG.md`](CHANGELOG.md).

## License

MIT
