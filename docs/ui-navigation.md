# UI / navigation

- Horizontal pages: **Weather ↔ Usage ↔ Trend ↔ Clock ↔ Settings ↔ Notice ↔ Health**.
- Weather has vertical cards: **Now → Forecast → Sun → Air → Moon → Moonrise**;
  Trend has two vertical ranges: **5H ↔ 7D**.
- Both axes are **endless carousels**: dragging past the last page/card/range keeps
  following the finger and brings in the far end (Health ↔ Weather, Moonrise ↔
  Now, 7D ↔ 5H), and releasing commits the wrap. There is no end-of-strip
  resistance and no snapping back at the ends.
- Drag follows the finger and snaps; tap advances the current vertical strip when
  there is one, otherwise the page; Key1 follows the same rule. Dots: bottom row
  = pages, right column = weather card or Trend range.
- **The title bar shows battery percentage on every ordinary page**, immediately
  left of the clock. It uses the same colours as the Clock page's detailed battery
  row (red at ≤20 %, yellow at ≤40 %, green above), and its value is already part
  of `uiFrameKey()`, so a percentage change repaints the visible page without a new
  poll. The title and note are clipped before this right-hand battery/clock group.
- **A tap on the title bar is not a page turn**: it refreshes the visible page's
  data immediately (`forceRefreshVisible()` in `main.cpp`). The bar is where the
  Usage page already reports its data age, so cause and effect sit together, and
  the pager tap is swallowed so the page does not also advance. Rate-limited to
  one per 5 s, and it clears the job's backoff on purpose — a person asking for
  fresh numbers has decided the screen is stale. Settings and Notice have no
  outbound fetch, so their title-bar tap is swallowed without starting a poll.
- The two side keys (left = IO18, right = BOOT) mirror the horizontal swipe and
  **push the content the way the key sits**: left = content slides left / next
  page enters from the right, right = content slides right / previous page
  enters from the left. They are always on the page axis (even on Weather) and,
  like the swipe, wrap at the ends. Unlike Key1 they are not context-sensitive,
  and they do not dismiss the thinking animation. While an agent card is up they
  step the card stack instead (see [Agent cards](#agent-cards-thinking--needs-you)).
- Weather cards reserve the right `WC_R` margin so content never collides with the
  card dots.

Composition lives in `src/ui_compose.{h,cpp}` (it picks the page/card(s) to draw
for the current pager state, including the two-tile swipe transition) and the
gesture/state machine in `src/pager.{h,cpp}`. The neutral page/card enums are in
`src/ui_model.h`, which is deliberately free of any drawing or hardware
dependency so `pager.cpp` can reason about pages without pulling in the display.

Text is rendered with LVGL Montserrat (anti-aliased, all copy in English) — see
[text-lvgl.md](text-lvgl.md). Text helpers take and return **logical** units.

## Agent cards (Thinking / Needs you)

The PC drives these over the device channel ([pc-bridge.md](pc-bridge.md)); they
are not part of the carousel and have no page dots of their own.

- **One card per live session.** A card is a breathing ring (`drawBreathingRing()`
  in `src/ui/cards.cpp`) plus three lines: the state ("Thinking..." blue, "Needs
  you" amber with a `!`), the project (`repo • tool` when working, the question
  when blocked), and the footer — that session's own elapsed time on the right,
  its position in the stack (`2/3`) on the left. Card 0 is the session that owns
  the screen (blocked longest if anything is waiting, else the most recently
  active), which is why one session looks exactly like the original screen.
- **The horizontal axis is the card stack.** Swipe, either side key, or a tap
  steps to the next card (`pagerSetAgentMode()` in `pager.cpp`): a drag ratchets
  one card per 34 logical px so it answers while the finger is still down, since
  there is no slide animation here. Page dots are replaced by a row of session
  dots at the bottom. The page underneath never moves — dismissing a card lands
  exactly where the pager was left.
- **Waiting is modal, working is ambient.** A waiting session owns the panel until
  Key1 dismisses it (silently: no chime). A running one owns it for three seconds
  (`AGENT_HOLD_MS`) and then gives it back, because with several windows open
  "something is always running" would otherwise hide every other page all day.
  The hold is armed by the *newest session start* (`agentSessionsLastStart()`,
  taken together with the aggregate clock), so a second window beginning while the
  first is still working lights the panel and animates for three seconds too,
  instead of inheriting the first one's expired timer. A heartbeat moves nothing.
- **The status-bar chip** (`s_env.agentNote`, drawn by `statusBar()` in the note
  slot) is what is left when the cards are down: `running` / `2 running` in the
  working blue, `needs you` / `2 waiting` in amber (read from the session table,
  so a Key1 dismissal cannot hide a blocked session), and `esp32 done` /
  `esp32 failed` for eight seconds after a completion that the aggregate state
  does not otherwise announce. A completion wakes the panel as well (there is no
  card left to draw by the time the session is removed), so on a dimmed dashboard
  the chip is the whole message. Key1 with the cards down re-opens them.
- The screens are redrawn at the animation cadence (`ANIM_FRAME_MS`, 60 ms) and
  never participate in `uiFrameKey()` — they are either on or off.


## Usage page (and its "re-authorise" state)

Three meters — 5-hour rolling / weekly / monthly — each with a percentage, a bar,
a spend figure (`$3.20/$10.00`, left of the countdown on the same line), and a
reset countdown, drawn green under 30 %, yellow to 60 %, red above
(`src/ui/cards.cpp`, `uiDrawUsage`).

**Two pace models, one tag.** The 5-hour row's **OVER** is a real projection
(`src/util/usage_pace.h`): spend + (current rate × time to reset), where the rate
is the one the device measures from its own RAM ring (`trendBurnPerHour()`, so
this page and the Trend page cannot disagree). Only the 5-hour meter gets that
treatment — it is the only one with a measured rate.

Week/month get the *even-burn* model instead: what is spent against how much of
the window has elapsed (`elapsedPct()` from the countdown and a known window
length), with ten points of slack. It assumes spending is roughly uniform across
the window — a stated assumption, not a measurement — which is why it is a
different function rather than the 5-hour rate pushed through the same formula.
Both end in the same `OVER` tag, so the row is one word either way.

**The title bar answers "is this current?".** The status-bar dot means WiFi,
which says nothing about the last poll, and three unchanged bars look identical
in both cases. So the Usage page draws the age of the last *successful* usage
poll next to its title (`12m old`, yellow) once it passes the idle period + 60 s,
and nothing at all while the data is fresh — a note that is always there would
tick every second and repaint a panel nobody needs repainting. The threshold
uses the idle period because the device legitimately polls every three minutes
when it has been untouched; calling that stale would train the eye to ignore it.
`UiEnv::usageStale`/`usageAgeSec` carry it, and the frame key mixes the age only
while stale and only on this page (quantised to 5 minutes).

The 5-hour row can also carry an **OVER** tag (yellow, left of the countdown).
Crossing 80 % and 100 % of the rolling meter plays a cue (the "needs you" taps
and the low note, reused) exactly once per window, from the host-tested state
machine in `src/util/usage_alert.h`. A window roll-over is detected from the
meter losing spend, not from its countdown: two windows of the same length
report the same countdown. It respects the `chime` setting and, like the
re-authorise cue, only ever fires on a successful poll.

The page has one other state: when the worker has no usable
refresh token, the bars are replaced by **AUTH NEEDED** (yellow) or **AUTH
EXPIRED** (red, when the meter had data to lose) plus the way out —
`run tools/authorize.py` / `then uploadfs` — because a token the endpoint has
refused is terminal and will never fill the bars again, while three grey rows
look exactly like a fetch that is still in flight. It mirrors the Air card's
missing-`waqi_token` message.

The state comes from `fetchTaskTokensValid()` (`UiEnv::authNeeded`), which is
only false for a token refusal or a device that was never authorised — a fetch
that failed on the network leaves it true, so a flaky link cannot raise a false
alarm. The hand-off from working to dead plays the `failed` cue once (seeded
from the boot state, so an unconfigured device does not beep at every power-on).

## Weather cards (Forecast)

The second card is a three-day forecast: `Today / Tomorrow / <weekday>`, hi/lo and
the chance of rain (blue at ≥50%), from Open-Meteo (`api.open-meteo.com`) rather
than wttr.in. That is a data-source decision, not a preference: wttr.in's JSON is
~50 KB and `http_client` caps a body at 4 KB, while Open-Meteo returns just the
five daily arrays (<1 KB), needs no key, and takes the coordinates the moon API
already uses. `timezone=auto` makes each bucket the *local* day, so "Today" needs
no date math in the firmware; the weekday label comes from
`weekdayFromIsoDate()` (`src/util/time_util.h`). The WMO code → short label
mapping and the parser are in `src/parse/weather_parse.h`, host-tested; a null
rain probability is drawn as nothing rather than "0%".

## Clock page (device identity)

The Clock page is the device's own status page — the clock, the date, the battery
— so it is also where the device says **how to reach it**:

```
      192.168.20.31        ← the LAN address, or "no IP" while offline
         BLE on            ← the fallback came up (green) / did not (muted)
```

The address is packed into `UiEnv::ipv4` and mixed into `uiFrameKey()`, so a DHCP
change repaints the page on its own and the page still costs nothing when nothing
changed. It is here rather than in the status bar because that bar is per-card and
already carries the online dot, the title and the clock; and it is here rather than
behind a gesture because reading an address off a screen should not require knowing
a secret. It is also the answer to a real problem: mDNS does not cross a VLAN
boundary, so `usage-monitor.local` can simply not resolve on a segmented network,
and this saves reaching for a serial console to find the IP.

### The charging animation

The battery row (`drawBatteryRow()` in `src/ui/cards.cpp`) is the one animated
thing outside the agent screens. While charging:

- a **shimmer sweeps the whole pill**, left cap to right cap, once every 2 s
  (`BAND_MS`) — like a phone's charging bar, not just the filled part: it is
  bright where it crosses the fill and a dim wash where it crosses the empty
  track, so the bar reads as one strip being fed. It is three overlapping rounded
  pills trailing a bright head, clamped to the track, so it never squares off
  either end of the bar;
- the percentage and the `charging` word **breathe** between the pill's colour and
  near-white (1.6 s), and a small bolt after them breathes with it
  (`drawChargeBolt()`, its own 10 px glyph — the weather one is 18 px and offset);
- two outlines just outside the pill **glow** on the same breath.

`full` (`usbPresent` without `charging`) is deliberately **static**: one steady
faint halo, no sweep. A device that keeps blinking after the charge finished is
lying about its state, and the two conditions read differently at a glance because
of it.

Three pieces have to agree, and each has its own host-tested gate —
`charge_anim::active(charging, dimmed, page)` in `src/util/charge_anim.h`:

| Where | What it does |
|---|---|
| `uiFrameKey()` (`main.cpp`) | mixes `now / CHARGE_ANIM_MS` (80 ms ≈ 12 fps) only while the gate is open, so the sweep gets a repaint without making any other page or the dimmed panel pay for one |
| `uiSetAnimMs()` (`main.cpp` → `primitives.cpp`) | hands the card a clock; **0 means "draw a static frame"**, which is what the dimmed panel and the `FRAME_DUMP` walk get |
| `drawBatteryRow()` | draws the breath from that clock, so it moves exactly when the key moves |

The *shape* of the sweep is pure math in `src/util/charge_anim.h` (band position,
the fade-out at both ends that hides the wrap, and the "fill too short to animate"
case), because a band that pops in at full brightness or spills over a rounded cap
is a rendering bug no compiler catches. It is covered by `test/test_util`.

Two things to keep in mind when editing this page:

- **`uiDrawPageDots()` draws across it.** The page dots sit at `SAFE_B - 5`
  (= 211) centred, so this page's content has to stay above y≈205.
- **`BLE on` is not "advertising".** It means the peripheral was brought up
  (controller running, service registered). The BLE library keeps no advertising
  state and exposes nothing to query (its GAP handlers are empty), so a scan from
  the PC — `tools/ble-bridge.py --scan` — remains the only real test.

## Health page

The last page (`src/ui/health.cpp`) is the device describing itself: WiFi (or
`down`), uptime, free heap (internal / PSRAM), the outcome and age of the last
fetch, that fetch's DNS and TLS timings, the firmware version, and a footer line
for the two booleans (`token ok • BLE on`). It exists because all of that used to
be visible only over USB CDC — `diag`'s periodic line and `tools/link_probe.py` —
which is exactly the cable you do not want to reach for when the panel looks
stale. It is read-only by construction: nothing on the page starts a fetch,
writes flash or touches the radio.

Data comes from `main.cpp`'s `refreshEnv()` (the existing 1 Hz tick) filling a
`HealthData` (`src/data_types.h`), deliberately **not** from `src/diag.*`, which
is documented as temporary. The two HTTP phase times are a best-effort
cross-task read of single 32-bit words (`httpLastTimings()`).

One layout note and one rendering note:

- Page dots at `SAFE_B - 5` (= 211): content stays above y≈205, like Clock.
- **The frame key is quantised for this page.** Health is the only page whose
  content moves on its own, so `uiFrameKey()` mixes its fields in — but only while
  Health is the visible page, and only after rounding (uptime to the minute, rssi
  to 5 dBm, heap to 4 KB/64 KB, fetch age to 10 s). Raw values would mean a
  full-frame push every second; the quantisation keeps the "a static minute costs
  zero renders" property that pays for the animation screens.

## Trend page

The Trend page (`src/ui/trend.cpp`) has two vertical ranges, **5H** and **7D**.
A tap or vertical swipe switches them; horizontal swipes and side keys still
change pages. The range state is independent of the weather-card selection, so
viewing 7D and then opening Weather does not move Weather off the card you left
it on.

### 5H — rolling detail

The 5H view plots the rolling meter as cost: headline spend, `$/h` burn rate,
time-to-limit, a cumulative curve and per-poll bars. It reads a ring
(`src/usage_history.*`) that `serviceFetch()` appends to on each successful
`FETCH_USAGE`. The pure math lives in `src/util/trend_util.h` (microcents → `$`,
burn rate, ETA) and is host-tested. `UsageData` carries the
`usedMicroCents` / `limitMicroCents` fields the console sends per meter.

The ring survives a reboot. Its timestamps are boot-relative `millis()`, so
`src/trend_store.cpp` stores wall-clock epochs in `/trend.txt`, prunes to the
current 5-hour window at boot and rebases onto the new boot's timeline
(`trendNowSec()`). Writes are coalesced to five minutes and flushed on power-off
and OTA. The line format is in `src/util/trend_store_util.h` and host-tested.

### 7D — observed daily spend

The 7D view shows seven local-calendar-day bars, today highlighted, the observed
total, daily average and `n/7 obs` observed-day count. It is derived from the
**weekly** cumulative meter rather than the 5-hour ring: each successful usage
poll adds the positive weekly delta to its local day; a drop is a weekly reset
and the new value is that interval's spend. A reset also marks the day incomplete,
because the old week's final interval between polls is no longer observable. Any
interval crossing local midnight marks both days partial — even a normal
few-minute poll — because its exact split is unknowable.

`src/usage_day.*` owns the pure, host-tested aggregation. A day with no observed
interval is drawn as an empty slot, not `$0`; a polling gap over 15 minutes marks
the day orange/incomplete. The first sample after boot or file loss is only a
baseline, so the device never invents spend from before it started observing.
`usageDayAdvance()` rolls the window from the clock once per second, so midnight
still moves even when usage polls fail. Seven small aggregates are stored in
`/usage-day.txt` through an atomic temp-file rename,
coalesced to five minutes and flushed on the same shutdown/OTA paths as 5H.
Changing `tz_offset_min` clears the week because local-midnight buckets from two
offsets are not comparable.

## Settings page

The Settings page sits between Clock and Notice. It exposes the four controls
that are safe to apply live and persist without touching `config.json`:

| Row | Touch |
|---|---|
| Brightness 1–4 | left half `-`, right half `+` |
| Chime on/off | tap toggles |
| Volume 0–5 | left half `-`, right half `+` |
| Edge chime on/off | tap toggles (retained while main chime is off) |

A row press is remembered and applied only when release is classified as a tap;
the pager swallow prevents that tap from also turning the page. A drag starting
on a row clears the pending setting and reaches the pager normally, so it never
writes flash. The first tap on a dimmed panel only wakes it and never changes a
value.

The page calls the same `settingsFromQuery()` → `applyDeviceSettings()` path as
the signed PC tool: validate, save `/settings.json`, re-derive `s_cfg` from
`s_cfgBase`, apply live, and republish the partial override set to the status
channel. A failed flash write shows `SAVE FAILED` for three seconds. The title
bar does not start a fetch.

## Notice page

The second-to-last page, between Settings and Health, and usually empty:

```
        MEETING            ← kind, upper-cased (dim)
         12 min            ← countdown to the event (F_MED); "now" in amber
   Standup in the big room ← the pushed text, wrapped to 3 lines
```

`?notice=1&kind=…&text=…&ttl=…[&left=…]` (`src/parse/notice_parse.h`) is the one
remote string that *lingers*: it stays until the TTL runs out, which is what
makes "the next meeting is in 8 minutes" useful without the PC re-sending every
minute. The countdown is to the event (`left`), not to the expiry, and the device
ticks it locally; `?notice=1&clear=1` drops it now. Both are signed over the whole
query and require `status_key` in the same way `?agent=` does (bench mode when
there is no key — it is ephemeral, unlike settings).

Two rules follow from "lingers", and both are enforced in the parser, not trusted
from the client: **a TTL is mandatory** (an unexpiring notice is a lie waiting to
happen), and the text goes through the *same* sanitiser and field caps as
`?agent=` — printable ASCII only, sized so a fully percent-encoded request still
fits `STATUS_QUERY_MAX`. The card clips to the panel width itself rather than
trusting the client, exactly like the agent screens. Arriving does **not** wake
the panel: the display is only ever dimmed, so a reminder is readable when you
look without a chatty producer keeping the device awake. A notice expiring bumps
its revision, which is what repaints the page back to "no notice".

## No IMU / gestures

There is **no IMU/gesture handling**: the QMI8658 is not initialised and
`src/gestures.*` / `src/hw/imu.*` / `src/util/gesture_util.h` are gone. Shake,
double-tap, pickup, face-down blanking and gyro page-stepping were removed
deliberately — the face-down path was the only thing that could blank the panel
while the firmware kept running, and a false positive was indistinguishable from
a dead device. Navigation is touch + the keys (Key1 cycles; the left/right side
keys step the page axis); the panel is only ever dimmed (never blanked) when
idle.
