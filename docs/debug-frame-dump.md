# Debug: frame dump

Build with `-DFRAME_DUMP` to have the device walk the screens, stream each raw
RGB565 canvas over USB CDC (`FRAME <i> <w> <h>` + payload) and let a host script
rebuild PNGs — useful for checking layout without looking at the panel:

```bash
PLATFORMIO_BUILD_FLAGS='-DFRAME_DUMP' pio run -e esp32-usage-monitor -t upload
python3 tools/frame_dump.py /dev/cu.usbmodem1101 docs/screens --reset-run
```

This is how the layout (and the LVGL text pipeline) is verified without looking
at the panel. See also `docs/screens/` for the checked-in captures.

The five **WiFi setup screens** (boot connect, scanning, list, password, result)
are dumped first, as frames 10-14, from a seeded scan
(`wifiSetupDebugSeed()`, six names including a deliberately over-long one,
because an SSID's length is not ours to choose). They are otherwise unreachable:
`loop()` returns early while the setup screen is open, so the page walk below it
never runs. The walk seeds its own state rather than borrowing the device's, so
it runs whether or not the device is on the air — otherwise these frames could
only ever be captured from a device left without credentials.

The three **agent cards** come next, as frames 20-22 (`frameDumpAgentTick()`): the
one-session `Thinking...` card, a 2-of-3 card with the dots and the `2/3` footer,
and a 1-of-2 `Needs you` card with a question. They are drawn from `uiFrame()`'s
modal branch and need live sessions, so the walk seeds the cards itself — the only
way to check that layout is right without pushing real events at the device.

The main walk covers every page (including Settings), the five non-Now weather
cards, and an extra Trend 7D frame. These need real poll data; offline, the walk
uses placeholders after 60 s. It emits `FRAME_DONE` after the last canvas so the
host tool can stop without guessing how many frames the current UI has.
