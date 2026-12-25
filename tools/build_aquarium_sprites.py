#!/usr/bin/env python3
"""Generate glowing full-color RGB565 + Alpha sprites for the Cyber Aquarium.

Outputs `src/aquarium/aquarium_sprites.h` (const Flash arrays, ~55 KB total).
Optionally writes a preview PNG sheet via `--preview <path.png>` so the artwork
can be inspected on a PC before flashing.

All fish sprites face RIGHT (snout near x=w-1, tail near x=0) so runtime
spine-wave deformation can use u = (w - 1 - x) / (w - 1) uniformly (0 at head,
1 at tail), flipping horizontally when swimming left.

Pure Python standard library (math, struct, zlib) — zero external dependencies.
"""
from __future__ import annotations

import argparse
import math
import os
import struct
import zlib
from typing import Callable, Tuple

RGBA = Tuple[float, float, float, float]


def clamp(v: float, lo: float = 0.0, hi: float = 1.0) -> float:
    return lo if v < lo else (hi if v > hi else v)


def smoothstep(e0: float, e1: float, x: float) -> float:
    if e0 == e1:
        return 0.0 if x < e0 else 1.0
    t = clamp((x - e0) / (e1 - e0))
    return t * t * (3.0 - 2.0 * t)


def lerp(a: float, b: float, t: float) -> float:
    return a + (b - a) * t


def lerp_rgb(c0: Tuple[float, float, float], c1: Tuple[float, float, float], t: float) -> Tuple[float, float, float]:
    t = clamp(t)
    return (lerp(c0[0], c1[0], t), lerp(c0[1], c1[1], t), lerp(c0[2], c1[2], t))


def over(dst: RGBA, src: RGBA) -> RGBA:
    """Alpha-composite src over dst (straight RGBA in 0..1)."""
    sa = clamp(src[3])
    if sa <= 1e-5:
        return dst
    da = clamp(dst[3])
    oa = sa + da * (1.0 - sa)
    if oa <= 1e-5:
        return (0.0, 0.0, 0.0, 0.0)
    r = (src[0] * sa + dst[0] * da * (1.0 - sa)) / oa
    g = (src[1] * sa + dst[1] * da * (1.0 - sa)) / oa
    b = (src[2] * sa + dst[2] * da * (1.0 - sa)) / oa
    return (clamp(r), clamp(g), clamp(b), clamp(oa))


def add_glow(dst: RGBA, rgb: Tuple[float, float, float], strength: float) -> RGBA:
    s = clamp(strength)
    if s <= 1e-5:
        return dst
    if dst[3] <= 1e-5:
        return (clamp(rgb[0]), clamp(rgb[1]), clamp(rgb[2]), clamp(s))
    return (
        clamp(dst[0] + rgb[0] * s),
        clamp(dst[1] + rgb[1] * s),
        clamp(dst[2] + rgb[2] * s),
        clamp(max(dst[3], s)),
    )


def rgb_to_565(r: float, g: float, b: float) -> int:
    ri = int(clamp(r) * 31.0 + 0.5)
    gi = int(clamp(g) * 63.0 + 0.5)
    bi = int(clamp(b) * 31.0 + 0.5)
    return (ri << 11) | (gi << 5) | bi


def draw_eye(col: RGBA, nx: float, ny: float, ex: float, ey: float, er: float,
             iris_rgb: Tuple[float, float, float]) -> RGBA:
    d = math.hypot(nx - ex, ny - ey)
    if d > er * 1.45:
        return col
    # Outer glow ring
    ring_a = smoothstep(er * 1.35, er * 0.9, d)
    col = over(col, (iris_rgb[0], iris_rgb[1], iris_rgb[2], ring_a))
    # Dark pupil
    pup_a = smoothstep(er * 0.68, er * 0.52, d)
    col = over(col, (0.03, 0.05, 0.10, pup_a))
    # Specular catchlight
    sd = math.hypot(nx - (ex + er * 0.25), ny - (ey - er * 0.28))
    sp_a = smoothstep(er * 0.34, er * 0.14, sd)
    col = over(col, (1.0, 1.0, 1.0, sp_a))
    return col


# ---------------------------------------------------------------------------
# Species shaders: take normalized (u, v) in [-1, 1] x [-1, 1], facing RIGHT
# (u = +1 is snout right edge, u = -1 is tail left edge, v = -1 top, v = +1 bottom)
# ---------------------------------------------------------------------------

def shader_neon_tetra(u: float, v: float) -> RGBA:
    col: RGBA = (0.0, 0.0, 0.0, 0.0)

    # Forked translucent tail fin: u in [-0.98, -0.36]
    if -0.98 <= u <= -0.34:
        t = (-0.34 - u) / 0.64  # 0 at peduncle, 1 at tail tip
        half_h = lerp(0.14, 0.72, t ** 0.85)
        fork_in = lerp(0.0, 0.30, smoothstep(0.35, 1.0, t))
        av = abs(v)
        if av <= half_h + 0.06 and av >= fork_in - 0.05:
            edge_out = smoothstep(half_h + 0.05, half_h - 0.05, av)
            edge_in = smoothstep(fork_in - 0.05, fork_in + 0.05, av) if fork_in > 0.01 else 1.0
            tip_fade = smoothstep(1.0, 0.80, t)
            rays = 0.75 + 0.25 * math.sin(v * 26.0)
            fin_rgb = lerp_rgb((0.15, 0.85, 1.0), (1.0, 0.35, 0.55), smoothstep(-0.15, 0.35, v))
            col = over(col, (fin_rgb[0], fin_rgb[1], fin_rgb[2], edge_out * edge_in * tip_fade * 0.62 * rays))

    # Dorsal fin (top): u in [-0.18, 0.26], v < -0.18
    if -0.25 <= u <= 0.30 and v < -0.10:
        du = (u - 0.02) / 0.24
        top_y = -0.32 - 0.52 * max(0.0, 1.0 - (du + 0.15) ** 2) * smoothstep(1.0, -0.4, du)
        if v >= top_y - 0.06:
            fa = smoothstep(top_y - 0.05, top_y + 0.06, v) * smoothstep(0.28, 0.14, u) * smoothstep(-0.24, -0.08, u)
            rays = 0.8 + 0.2 * math.sin((u * 18.0 - v * 6.0))
            col = over(col, (0.20, 0.92, 1.0, fa * 0.58 * rays))

    # Ventral/anal fin (bottom): u in [-0.30, 0.12], v > 0.15
    if -0.32 <= u <= 0.15 and v > 0.12:
        bot_y = 0.26 + 0.32 * smoothstep(-0.30, -0.05, u) * smoothstep(0.15, -0.05, u)
        if v <= bot_y + 0.05:
            fa = smoothstep(bot_y + 0.05, bot_y - 0.06, v) * smoothstep(-0.32, -0.16, u) * smoothstep(0.14, 0.02, u)
            col = over(col, (1.0, 0.32, 0.45, fa * 0.48))

    # Main sleek torpedo body: u in [-0.46, 0.92]
    if -0.50 <= u <= 0.95:
        t = (u + 0.46) / 1.38  # 0 at tail base, 1 at snout
        if 0.0 <= t <= 1.0:
            # Asymmetric fish silhouette: fuller near front-mid, tapered to tail
            half_h = 0.44 * math.sin(math.pi * (t ** 0.72))
            half_h = max(half_h, 0.09 * (1.0 - t))
            if abs(v) <= half_h + 0.06:
                body_a = smoothstep(half_h + 0.045, half_h - 0.035, abs(v))
                # Cylindrical 3D shading
                vn = clamp(v / max(half_h, 0.05), -1.0, 1.0)
                shade = 0.55 + 0.45 * math.sqrt(max(0.0, 1.0 - vn * vn * 0.85))
                # Base silver-indigo body
                base = lerp_rgb((0.06, 0.18, 0.34), (0.72, 0.92, 1.0), smoothstep(-0.7, 0.85, vn))
                # Electric cyan-blue neon lateral stripe (the signature glow!)
                stripe_center = -0.16 + 0.08 * (1.0 - t)
                stripe = math.exp(-((v - stripe_center) / 0.16) ** 2) * smoothstep(0.02, 0.20, t) * smoothstep(1.0, 0.82, t)
                # Cardinal crimson glowing lower posterior half
                red_band = smoothstep(0.02, 0.22, vn) * smoothstep(0.74, 0.34, t) * smoothstep(-0.02, 0.14, t)
                r = base[0] * shade
                g = base[1] * shade
                b = base[2] * shade
                # Mix cardinal red
                r, g, b = lerp_rgb((r, g, b), (1.0, 0.12, 0.28), red_band * 0.95)
                # Add electric neon cyan stripe
                r = clamp(r + 0.15 * stripe)
                g = clamp(g + 0.98 * stripe)
                b = clamp(b + 1.00 * stripe)
                # Rim specular highlight along top back
                rim = smoothstep(-0.55, -0.95, vn) * 0.45
                r, g, b = clamp(r + rim * 0.4), clamp(g + rim * 0.9), clamp(b + rim)
                col = over(col, (r, g, b, body_a))

    # Bright cyan-rimmed eye
    col = draw_eye(col, u, v, 0.65, -0.05, 0.13, (0.15, 0.95, 1.0))
    return col


def shader_jellyfish(u: float, v: float) -> RGBA:
    col: RGBA = (0.0, 0.0, 0.0, 0.0)

    # Glowing dome bell occupies v in [-0.90, 0.28], u in [-0.82, 0.82]
    # Shift bell center slightly up so oral frills hang down to v ~ 0.92
    bu = u / 0.78
    bv = (v + 0.24) / 0.62  # -1 at apex, 0 at bell rim
    if bv <= 0.38:
        # Dome boundary: upper semi-ellipse with subtle scalloped rim
        scallop = 0.06 * math.cos(bu * math.pi * 4.0)
        rim_v = 0.16 + scallop
        if bv <= rim_v + 0.10:
            # Radial distance in dome space
            dome_r = math.hypot(bu, min(bv, 0.0))
            if bv < 0.0:
                inside = smoothstep(1.04, 0.88, dome_r)
            else:
                # Below equator, flare slightly inward to scalloped margin
                w_at = 1.0 + 0.05 * math.sin(bv * 6.0)
                inside = smoothstep(w_at + 0.06, w_at - 0.08, abs(bu)) * smoothstep(rim_v + 0.06, rim_v - 0.04, bv)

            if inside > 1e-4:
                # Translucent glass-like rim glow (Fresnel effect: brighter near edges)
                edge_glow = smoothstep(0.35, 0.96, abs(bu)) * 0.65 + smoothstep(0.02, rim_v, bv) * 0.45
                # Bioluminescent radial ribs
                ribs = 0.5 + 0.5 * math.cos(bu * math.pi * 5.0)
                rib_mask = ribs * smoothstep(-0.95, -0.15, bv) * 0.35
                # Color: electric cyan-aqua exterior, glowing magenta-violet inner mantle
                core_d = math.hypot(bu * 1.15, (bv + 0.22) * 1.3)
                core = math.exp(-core_d * core_d * 2.4)
                shell_rgb = lerp_rgb((0.12, 0.88, 1.0), (0.68, 0.30, 1.0), smoothstep(0.85, 0.15, abs(bu)))
                c_rgb = lerp_rgb(shell_rgb, (1.0, 0.42, 0.92), core * 0.75)
                c_rgb = (
                    clamp(c_rgb[0] + edge_glow * 0.25 + core * 0.35),
                    clamp(c_rgb[1] + edge_glow * 0.65 + rib_mask * 0.5 + core * 0.30),
                    clamp(c_rgb[2] + edge_glow * 0.85 + rib_mask * 0.6 + core * 0.35),
                )
                alpha = inside * clamp(0.34 + edge_glow * 0.55 + core * 0.55 + rib_mask * 0.25, 0.0, 0.96)
                col = over(col, (c_rgb[0], c_rgb[1], c_rgb[2], alpha))

    # Inner glowing oral arms / frills hanging below bell rim (v in [0.05, 0.92])
    if v > 0.0:
        for idx, (ox, amp, freq, rgb) in enumerate([
            (-0.22, 0.08, 7.0, (0.20, 0.95, 1.0)),
            (0.00,  0.07, 6.0, (1.00, 0.45, 0.95)),
            (0.22,  0.08, 7.5, (0.55, 0.55, 1.0)),
        ]):
            t = clamp((v - 0.02) / 0.88)
            cx = ox + amp * math.sin(t * freq + idx * 1.7)
            dist = abs(u - cx)
            w = lerp(0.11, 0.03, t)
            a = smoothstep(w + 0.04, w * 0.2, dist) * smoothstep(0.0, 0.12, t) * smoothstep(1.0, 0.65, t)
            col = over(col, (rgb[0], rgb[1], rgb[2], a * 0.68))

    return col


def shader_blue_tang(u: float, v: float) -> RGBA:
    col: RGBA = (0.0, 0.0, 0.0, 0.0)

    # Glowing golden-yellow triangular tail fin: u in [-0.96, -0.34]
    if -0.98 <= u <= -0.30:
        t = (-0.32 - u) / 0.64
        if 0.0 <= t <= 1.0:
            half_h = lerp(0.14, 0.66, t)
            av = abs(v)
            if av <= half_h + 0.05:
                ea = smoothstep(half_h + 0.04, half_h - 0.04, av) * smoothstep(1.0, 0.88, t)
                # Subtle black top/bottom edge on yellow tail (authentic regal tang detail)
                edge_dark = smoothstep(half_h - 0.10, half_h - 0.02, av) * 0.65
                tail_rgb = lerp_rgb((1.0, 0.92, 0.12), (1.0, 0.68, 0.04), t * 0.5)
                tail_rgb = lerp_rgb(tail_rgb, (0.04, 0.08, 0.18), edge_dark)
                col = over(col, (tail_rgb[0], tail_rgb[1], tail_rgb[2], ea * 0.92))

    # Sweeping dorsal and anal fins
    if -0.38 <= u <= 0.62:
        t = (u + 0.38) / 1.0
        fin_h = 0.68 * math.sin(math.pi * (t ** 0.8)) + 0.16
        if abs(v) <= fin_h + 0.05 and abs(v) > 0.35:
            fa = smoothstep(fin_h + 0.04, fin_h - 0.04, abs(v))
            rim = smoothstep(fin_h - 0.10, fin_h - 0.02, abs(v))
            frgb = lerp_rgb((0.05, 0.42, 1.0), (0.15, 0.90, 1.0), rim * 0.85)
            col = over(col, (frgb[0], frgb[1], frgb[2], fa * 0.78))

    # Tall oval reef-fish body: u in [-0.42, 0.90]
    if -0.45 <= u <= 0.94:
        t = (u + 0.42) / 1.32
        if 0.0 <= t <= 1.0:
            half_h = 0.64 * math.sin(math.pi * (t ** 0.78))
            half_h = max(half_h, 0.12 * (1.0 - t))
            if abs(v) <= half_h + 0.05:
                ba = smoothstep(half_h + 0.04, half_h - 0.03, abs(v))
                vn = clamp(v / max(half_h, 0.05), -1.0, 1.0)
                shade = 0.58 + 0.42 * math.sqrt(max(0.0, 1.0 - vn * vn * 0.8))
                # Electric cobalt-to-azure blue
                body_rgb = lerp_rgb((0.06, 0.55, 1.0), (0.02, 0.24, 0.88), smoothstep(-0.8, 0.7, vn))
                # Iconic dark navy palette band curving from eye toward tail
                band_y = -0.18 + 0.22 * math.cos((t - 0.5) * 3.1)
                band_d = abs(v - band_y)
                palette = smoothstep(0.22, 0.10, band_d) * smoothstep(0.06, 0.22, t) * smoothstep(0.88, 0.72, t)
                # Yellow wedge extending slightly into tail base
                tail_wedge = smoothstep(0.20, 0.02, t) * smoothstep(0.26, 0.08, abs(v))
                r, g, b = body_rgb[0] * shade, body_rgb[1] * shade, body_rgb[2] * shade
                r, g, b = lerp_rgb((r, g, b), (0.03, 0.06, 0.16), palette * 0.88)
                r, g, b = lerp_rgb((r, g, b), (1.0, 0.88, 0.10), tail_wedge * 0.95)
                # Glowing cyan top highlight
                rim = smoothstep(-0.55, -0.95, vn) * 0.55
                r, g, b = clamp(r + rim * 0.2), clamp(g + rim * 0.85), clamp(b + rim)
                col = over(col, (r, g, b, ba))

    # Glowing yellow pectoral fin accent on mid-body
    px, py = (u - 0.18) / 0.22, (v - 0.16) / 0.15
    pd = math.hypot(px, py)
    if pd < 1.1:
        pa = smoothstep(1.05, 0.55, pd) * smoothstep(-0.8, 0.6, px)
        col = over(col, (1.0, 0.88, 0.18, pa * 0.78))

    col = draw_eye(col, u, v, 0.62, -0.12, 0.12, (0.35, 0.90, 1.0))
    return col


def shader_clownfish(u: float, v: float) -> RGBA:
    col: RGBA = (0.0, 0.0, 0.0, 0.0)

    # Rounded fan tail fin: u in [-0.96, -0.34]
    if -0.98 <= u <= -0.30:
        cx, cy = (u + 0.58) / 0.36, v / 0.52
        d = math.hypot(cx, cy)
        if d <= 1.08 and u <= -0.34:
            ta = smoothstep(1.04, 0.84, d)
            rim = smoothstep(0.76, 0.96, d)
            trgb = lerp_rgb((1.0, 0.45, 0.05), (1.0, 0.90, 0.55), rim * 0.7)
            col = over(col, (trgb[0], trgb[1], trgb[2], ta * 0.85))

    # Scalloped dorsal & ventral fins
    if -0.34 <= u <= 0.45:
        t = (u + 0.34) / 0.79
        dorsal_h = 0.52 + 0.26 * math.sin(math.pi * t)
        if abs(v) <= dorsal_h + 0.05 and abs(v) > 0.30:
            fa = smoothstep(dorsal_h + 0.04, dorsal_h - 0.04, abs(v))
            rim = smoothstep(dorsal_h - 0.08, dorsal_h - 0.01, abs(v))
            frgb = lerp_rgb((1.0, 0.48, 0.06), (0.95, 0.98, 1.0), rim * 0.75)
            col = over(col, (frgb[0], frgb[1], frgb[2], fa * 0.78))

    # Plump rounded clownfish body: u in [-0.42, 0.88]
    if -0.45 <= u <= 0.92:
        t = (u + 0.42) / 1.30
        if 0.0 <= t <= 1.0:
            half_h = 0.54 * math.sin(math.pi * (t ** 0.72))
            half_h = max(half_h, 0.14 * (1.0 - t))
            if abs(v) <= half_h + 0.05:
                ba = smoothstep(half_h + 0.04, half_h - 0.03, abs(v))
                vn = clamp(v / max(half_h, 0.05), -1.0, 1.0)
                shade = 0.58 + 0.42 * math.sqrt(max(0.0, 1.0 - vn * vn * 0.82))
                orange = lerp_rgb((1.0, 0.62, 0.08), (1.0, 0.32, 0.02), smoothstep(-0.7, 0.8, vn))
                r, g, b = orange[0] * shade, orange[1] * shade, orange[2] * shade

                # Three iconic glowing white vertical bands with thin dark indigo border
                # Head band (t~0.76), mid band (t~0.44), tail band (t~0.14)
                band_val = 0.0
                border_val = 0.0
                for bt, bw in [(0.75, 0.065), (0.44, 0.085), (0.14, 0.055)]:
                    curve = 0.04 * (vn * vn)
                    dt = abs(t - (bt - curve))
                    band_val = max(band_val, smoothstep(bw + 0.018, bw - 0.012, dt))
                    border_val = max(border_val, smoothstep(bw + 0.045, bw + 0.015, dt) * smoothstep(bw - 0.01, bw + 0.015, dt))

                r, g, b = lerp_rgb((r, g, b), (0.06, 0.08, 0.18), border_val * 0.85)
                r, g, b = lerp_rgb((r, g, b), (0.94, 0.99, 1.0), band_val * 0.96)
                # Warm top rim glow
                rim = smoothstep(-0.55, -0.95, vn) * 0.35
                r, g, b = clamp(r + rim), clamp(g + rim * 0.7), clamp(b + rim * 0.3)
                col = over(col, (r, g, b, ba))

    col = draw_eye(col, u, v, 0.64, -0.10, 0.12, (1.0, 0.75, 0.25))
    return col


def shader_puffer(u: float, v: float) -> RGBA:
    col: RGBA = (0.0, 0.0, 0.0, 0.0)

    # Cute little fanned tail on the left: u in [-0.95, -0.45]
    if -0.96 <= u <= -0.42:
        t = (-0.42 - u) / 0.52
        if 0.0 <= t <= 1.0:
            half_h = lerp(0.10, 0.34, t)
            if abs(v) <= half_h + 0.05:
                ta = smoothstep(half_h + 0.04, half_h - 0.04, abs(v)) * smoothstep(1.0, 0.82, t)
                col = over(col, (1.0, 0.84, 0.42, ta * 0.72))

    # Plump round body centered slightly right: (0.12, 0.04), rx=0.68, ry=0.62
    bx = (u - 0.12) / 0.68
    by = (v - 0.04) / 0.62
    d = math.hypot(bx, by)
    if d <= 1.06:
        ba = smoothstep(1.04, 0.90, d)
        shade = 0.58 + 0.42 * math.sqrt(max(0.0, 1.0 - min(1.0, d * d) * 0.75))
        # Warm golden-amber back fading to glowing cream-aqua belly
        base = lerp_rgb((1.0, 0.72, 0.16), (0.88, 1.0, 0.94), smoothstep(-0.45, 0.55, by))
        r, g, b = base[0] * shade, base[1] * shade, base[2] * shade
        # Bioluminescent aqua dorsal spots
        if by < 0.15:
            sx = math.sin(u * 18.0 + 0.4) * math.cos(v * 16.0 - 0.2)
            spot = smoothstep(0.62, 0.88, sx) * smoothstep(0.15, -0.35, by)
            r, g, b = lerp_rgb((r, g, b), (0.20, 0.98, 0.95), spot * 0.75)
        # Rim glow
        rim = smoothstep(0.65, 0.98, d) * 0.45
        r, g, b = clamp(r + rim * 0.6), clamp(g + rim * 0.9), clamp(b + rim * 0.7)
        col = over(col, (r, g, b, ba))

    # Little translucent pectoral fin on cheek
    fx, fy = (u - 0.04) / 0.18, (v - 0.16) / 0.14
    fd = math.hypot(fx, fy)
    if fd < 1.1:
        fa = smoothstep(1.05, 0.55, fd)
        col = over(col, (0.70, 0.98, 1.0, fa * 0.60))

    # Big cute glossy eye
    col = draw_eye(col, u, v, 0.52, -0.14, 0.18, (0.25, 0.95, 0.92))
    return col


def shader_manta(u: float, v: float) -> RGBA:
    """Distant deep-ocean silhouette: wide gliding wings + slender whip tail."""
    col: RGBA = (0.0, 0.0, 0.0, 0.0)

    # Slender trailing whip tail: u in [-0.98, -0.22]
    if -0.98 <= u <= -0.20:
        t = (-0.20 - u) / 0.78
        ty = 0.06 * math.sin(t * 5.0)
        w = lerp(0.055, 0.015, t)
        a = smoothstep(w + 0.03, w * 0.2, abs(v - ty)) * smoothstep(1.0, 0.80, t)
        col = over(col, (0.08, 0.36, 0.60, a * 0.42))

    # Wide diamond wing body: u in [-0.28, 0.88]
    if -0.32 <= u <= 0.92:
        t = (u + 0.28) / 1.16
        if 0.0 <= t <= 1.0:
            # Diamond sweep peaking at t ~ 0.42
            if t < 0.42:
                half_h = 0.88 * ((t / 0.42) ** 0.75)
            else:
                half_h = 0.88 * (((1.0 - t) / 0.58) ** 0.85)
            # Subtle cephalic horn notch at very front
            if abs(v) <= half_h + 0.06:
                ba = smoothstep(half_h + 0.05, half_h - 0.06, abs(v))
                # Soft bioluminescent deep-teal edge, darker navy interior
                edge = smoothstep(0.45, 0.98, abs(v) / max(half_h, 0.05))
                rgb = lerp_rgb((0.04, 0.22, 0.42), (0.14, 0.62, 0.88), edge * 0.85)
                col = over(col, (rgb[0], rgb[1], rgb[2], ba * 0.50))

    return col


SPECIES = [
    ("SPR_NEON_TETRA", 64, 34, shader_neon_tetra),
    ("SPR_JELLYFISH",  56, 54, shader_jellyfish),
    ("SPR_BLUE_TANG",  72, 48, shader_blue_tang),
    ("SPR_CLOWNFISH",  62, 40, shader_clownfish),
    ("SPR_PUFFER",     52, 42, shader_puffer),
    ("SPR_MANTA",      96, 44, shader_manta),
]


def rasterize(w: int, h: int, fn: Callable[[float, float], RGBA], ss: int = 2):
    """Rasterize shader at ss x ss supersampling -> list of (rgb565, alpha8)."""
    pixels = []
    rgba_preview = []
    inv_ss2 = 1.0 / (ss * ss)
    for y in range(h):
        for x in range(w):
            pr = pg = pb = pa = 0.0
            for sy in range(ss):
                fy = (y + (sy + 0.5) / ss) / h
                v = fy * 2.0 - 1.0
                for sx in range(ss):
                    fx = (x + (sx + 0.5) / ss) / w
                    u = fx * 2.0 - 1.0
                    r, g, b, a = fn(u, v)
                    # Accumulate premultiplied for clean anti-aliased edges
                    pr += r * a
                    pg += g * a
                    pb += b * a
                    pa += a
            pa *= inv_ss2
            if pa > 1e-4:
                r = clamp(pr * inv_ss2 / pa)
                g = clamp(pg * inv_ss2 / pa)
                b = clamp(pb * inv_ss2 / pa)
            else:
                r = g = b = 0.0
                pa = 0.0
            a8 = int(pa * 255.0 + 0.5)
            if a8 < 4:
                a8 = 0
                c565 = 0
            else:
                c565 = rgb_to_565(r, g, b)
            pixels.append((c565, a8))
            rgba_preview.append((int(r * 255 + 0.5), int(g * 255 + 0.5), int(b * 255 + 0.5), a8))
    return pixels, rgba_preview


def write_png(path: str, w: int, h: int, rgb_bytes: bytearray) -> None:
    raw = bytearray()
    stride = w * 3
    for y in range(h):
        raw.append(0)
        raw.extend(rgb_bytes[y * stride:(y + 1) * stride])

    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def emit_header(out_path: str, baked) -> None:
    lines = [
        "#pragma once",
        "// Generated by tools/build_aquarium_sprites.py — do not edit by hand.",
        "// Full-color RGB565 + 8-bit Alpha sprites for the Cyber Aquarium.",
        "#include <stdint.h>",
        "",
        "struct AquariumSprite {",
        "  uint16_t w;",
        "  uint16_t h;",
        "  const uint16_t* rgb565;",
        "  const uint8_t*  alpha;",
        "};",
        "",
    ]

    total_bytes = 0
    for name, w, h, pixels, _ in baked:
        lname = name.lower()
        total_bytes += w * h * 3
        lines.append(f"static const uint16_t {lname}_rgb[{w * h}] = {{")
        row = []
        for i, (c565, _) in enumerate(pixels):
            row.append(f"0x{c565:04X}")
            if len(row) == 12 or i == len(pixels) - 1:
                lines.append("  " + ",".join(row) + ",")
                row = []
        lines.append("};")
        lines.append(f"static const uint8_t {lname}_a[{w * h}] = {{")
        row = []
        for i, (_, a8) in enumerate(pixels):
            row.append(f"{a8:3d}")
            if len(row) == 16 or i == len(pixels) - 1:
                lines.append("  " + ",".join(row) + ",")
                row = []
        lines.append("};")
        lines.append(f"static const AquariumSprite {name} = {{ {w}, {h}, {lname}_rgb, {lname}_a }};")
        lines.append("")

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))
    print(f"wrote {out_path} ({len(baked)} sprites, {total_bytes / 1024.0:.1f} KB flash)")


def emit_preview(path: str, baked) -> None:
    pad = 16
    cell_w = max(w for _, w, _, _, _ in baked) + pad * 2
    cell_h = max(h for _, _, h, _, _ in baked) + pad * 2
    cols = 3
    rows = (len(baked) + cols - 1) // cols
    W = cols * cell_w
    H = rows * cell_h
    buf = bytearray(W * H * 3)  # pure black background (AMOLED)
    for idx, (_, w, h, _, rgba) in enumerate(baked):
        cx = (idx % cols) * cell_w + (cell_w - w) // 2
        cy = (idx // cols) * cell_h + (cell_h - h) // 2
        for y in range(h):
            for x in range(w):
                r, g, b, a = rgba[y * w + x]
                if a == 0:
                    continue
                off = ((cy + y) * W + (cx + x)) * 3
                buf[off + 0] = (r * a) // 255
                buf[off + 1] = (g * a) // 255
                buf[off + 2] = (b * a) // 255
    write_png(path, W, H, buf)
    print(f"wrote preview {path} ({W}x{H})")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="src/aquarium/aquarium_sprites.h")
    ap.add_argument("--preview", default="", help="Optional PNG preview sheet path")
    args = ap.parse_args()

    baked = []
    for name, w, h, fn in SPECIES:
        pixels, rgba = rasterize(w, h, fn, ss=2)
        baked.append((name, w, h, pixels, rgba))

    emit_header(args.out, baked)
    if args.preview:
        emit_preview(args.preview, baked)


if __name__ == "__main__":
    main()
