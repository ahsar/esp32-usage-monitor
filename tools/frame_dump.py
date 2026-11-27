#!/usr/bin/env python3
"""Capture the firmware's -DFRAME_DUMP screen walk and rebuild it as PNGs.

Build with:  PLATFORMIO_BUILD_FLAGS='-DFRAME_DUMP' pio run -e esp32-usage-monitor -t upload
Then run:    python3 tools/frame_dump.py [port] [outdir] [--reset-run]

The device streams, per screen, a line "FRAME <idx> <w> <h>\\n" followed by
w*h*2 raw little-endian RGB565 bytes and a '\\n'. Useful for checking layout
without looking at the panel.
"""
import os
import re
import struct
import sys
import time
import zlib

import serial  # pyserial


def write_png(path, w, h, rgb_rows):
    """rgb_rows: list of bytearray rows, each w*3 bytes."""
    raw = bytearray()
    for row in rgb_rows:
        raw.append(0)          # filter type 0
        raw += row
    def chunk(tag, data):
        c = tag + data
        return struct.pack(">I", len(data)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def rgb565_to_rows(payload, w, h):
    rows = []
    for y in range(h):
        row = bytearray(w * 3)
        base = y * w * 2
        for x in range(w):
            c = payload[base + x * 2] | (payload[base + x * 2 + 1] << 8)
            r = (c >> 11) & 0x1F
            g = (c >> 5) & 0x3F
            b = c & 0x1F
            row[x * 3 + 0] = (r << 3) | (r >> 2)
            row[x * 3 + 1] = (g << 2) | (g >> 4)
            row[x * 3 + 2] = (b << 3) | (b >> 2)
        rows.append(row)
    return rows


def read_exact(ser, n, deadline):
    buf = bytearray()
    while len(buf) < n and time.time() < deadline:
        chunk = ser.read(min(65536, n - len(buf)))
        if chunk:
            buf += chunk
    return bytes(buf)


def main():
    reset_run = "--reset-run" in sys.argv[1:]
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    port = args[0] if len(args) > 0 else "/dev/cu.usbmodem1101"
    outdir = args[1] if len(args) > 1 else "."
    os.makedirs(outdir, exist_ok=True)

    open_deadline = time.time() + 30
    while True:
        try:
            ser = serial.Serial(port, 115200, timeout=0.3)
            break
        except (OSError, serial.SerialException):
            if time.time() >= open_deadline:
                raise
            time.sleep(0.2)
    ser.setDTR(False)
    ser.setRTS(False)
    time.sleep(0.3)
    if reset_run:
        # Same run-mode reset as serial_capture.py: hold EN low, leave IO0 high,
        # then release. Opening the port does not reset this board by itself.
        ser.dtr = False
        ser.rts = True
        time.sleep(0.1)
        ser.rts = False
        time.sleep(0.05)
    ser.reset_input_buffer()

    frames = 0
    last_frame = 0.0
    deadline = time.time() + 180
    while time.time() < deadline:
        line = ser.readline()
        if not line:
            # The walk emits a frame every 1.5 s. Once it has produced frames,
            # a longer quiet period means the main page walk is finished.
            if frames and time.time() - last_frame > 90:
                break
            continue
        if line.strip() == b"FRAME_DONE":
            break
        m = re.match(rb"^FRAME (\d+) (\d+) (\d+)\s*$", line.strip())
        if not m:
            if line.strip():
                print("skip:", line[:80])
            continue
        idx, w, h = int(m.group(1)), int(m.group(2)), int(m.group(3))
        payload = read_exact(ser, w * h * 2, deadline)
        if len(payload) < w * h * 2:
            print("short frame %d" % idx)
            break
        read_exact(ser, 1, deadline)   # trailing newline
        rows = rgb565_to_rows(payload, w, h)
        path = os.path.join(outdir, "frame_%d.png" % idx)
        write_png(path, w, h, rows)
        print("wrote %s (%dx%d)" % (path, w, h))
        frames += 1
        last_frame = time.time()
    ser.close()
    if frames == 0:
        print("no frames captured (is the firmware built with -DFRAME_DUMP?)")
        sys.exit(1)


if __name__ == "__main__":
    main()
