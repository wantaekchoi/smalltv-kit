#!/usr/bin/env python3
"""Bake the glowing jellyfish into features/jelly/sprite_jelly.h and assets/jelly/sheet.png.

  uv run --with pillow==13.0.0 tools/gen_jelly.py assets/jelly features/jelly

Not part of the build: the generated header is committed. Everything is in logical pixels (the device draws
each one as 2x2 screen pixels, 120 x 115 logical = the 240 x 230 rows that show whole; the device draws the background on to the last row, render.h kPaintH).
  sheet   N frames of one pulse, upright: bell + ribbon oral arms + their glow, 4 bits per pixel (palette
          index into kJellyGlow, 0 transparent), ordered dither baked in, cropped to the common box.
  tables  per frame: rim row, tentacle sway scale, the 9 thread tentacles' root x and 1/length, and
          brightness along a tentacle; render.cpp draws the tentacles from these and kJellySin.
  path    PATH positions + rotations of one diagonal crossing (bottom left to top right, a surge on each
          contraction), so render.cpp only rotates.
"""
import math
import os
import sys
from PIL import Image, ImageDraw, ImageFilter

N = 12                     # shape frames per pulse; keep in step with kJellyFrames in features/jelly/jelly.h
K = 12                     # pulses per crossing -> PATH = N*K ticks
LW, LH = 44, 112           # upright sprite canvas (logical px); tentacles reach down to about row 110
CX, CY = 22, 16            # pivot (middle of the bell) in the canvas
SS = 4                     # supersampling when drawing the shape
GW, GH = 120, 115          # logical screen
TILT = 38                  # degrees, heading up-right
WOBBLE = 4                 # degrees, two swings per crossing
FROM, TO = -135, 200       # pivot along the heading from mid screen: off screen at both ends, tips included
BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]
REGEN = "// Regenerate: uv run --with pillow==13.0.0 tools/gen_jelly.py assets/jelly features/jelly"


def q565(c):
    r, g, b = (max(0, min(255, int(v))) for v in c)
    return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3


# Additive glow palette: 0 transparent, then 5 levels each of teal (tentacles), lavender (bell), pink (arms).
TEAL = [(6, 34, 40), (12, 64, 74), (22, 104, 112), (50, 160, 160), (140, 235, 225)]
LAV = [(26, 16, 48), (46, 32, 86), (78, 60, 136), (130, 108, 196), (215, 200, 255)]
PINK = [(40, 10, 32), (74, 24, 60), (120, 46, 98), (190, 96, 160), (255, 190, 230)]
GLOW = [(0, 0, 0)] + TEAL + LAV + PINK
BG = [(5, 6, 22), (12, 8, 34), (22, 10, 46)]          # navy -> violet, dithered down the screen
SPARK = [(60, 110, 130), (150, 220, 230), (230, 180, 240)]


def ramp_index(hue, v, x, y):
    """hue 0 teal 1 lavender 2 pink, v 0..1 -> palette index, ordered dither between levels (render.cpp: tenIndex)."""
    lv = v * 5 + (BAYER[y % 4][x % 4] / 16 - 0.5) * (1.0 if v < 0.25 else 0.5)
    i = int(round(lv))
    return 0 if i <= 0 else 1 + hue * 5 + min(4, i - 1)


def pulse(t):
    """Contraction 0..1 (peak at t = .25), bell half-width and rim row, light front position."""
    c = max(0.0, math.sin(2 * math.pi * t))
    return c, 14.5 - 2.6 * c, 4 + 12 + 3 * c, (t - 0.2) % 1.0


def lum(s, wave):
    return 0.5 + 0.9 * math.exp(-((s - wave * 1.3) / 0.11) ** 2)


def shape(t):
    """Bell + oral arms for pulse phase t: LW x LH palette-index image (jelly_v2.py without the tentacles)."""
    c, a, rim, wave = pulse(t)
    W, H = LW * SS, LH * SS
    cx, top, a, b, rim = CX * SS, 4 * SS, a * SS, (12 + 3 * c) * SS, rim * SS
    bell = Image.new("L", (W, H)); bd = ImageDraw.Draw(bell)
    bd.chord([cx - a, top, cx + a, rim + b], 180, 360, fill=55)              # faint see-through body
    for k in range(3):                                                       # thin bright rim
        bd.arc([cx - a + k * SS, top + k * SS, cx + a - k * SS, rim + b - k * SS], 180, 360,
               fill=int((210 - 60 * k) * (0.7 + 0.3 * c)), width=SS)
    for k in range(4):                                                       # faint inner organ loops
        ox = cx + (k - 1.5) * a * 0.32
        bd.ellipse([ox - 2.2 * SS, rim - b * 0.55, ox + 2.2 * SS, rim - b * 0.2], outline=95, width=SS)
    for i in range(14):                                                      # scalloped skirt
        x = cx - a + (i + 0.5) * 2 * a / 14
        bd.ellipse([x - 1.4 * SS, rim - 0.6 * SS, x + 1.4 * SS, rim + 1.6 * SS], outline=150, width=SS)
    arm = Image.new("L", (W, H)); ad = ImageDraw.Draw(arm)
    for k in (-1, 0, 1):                                                     # frilly ribbon oral arms
        prev = None
        for i in range(40):
            s = i / 39
            ph = 2 * math.pi * (0.6 * t - 0.3 * s) + k * 1.7
            x = cx + k * 2.6 * SS + 2.6 * SS * math.sin(ph) * s
            y = rim + s * (42 + 5 * k) * SS
            wdt = SS * (1.0 + 1.6 * abs(math.sin(9 * s + k + 4 * t)) * (1 - s))
            v = 0.8 * (1 - s) ** 1.1 * lum(s * 0.6, wave)
            if prev:
                ad.line([prev, (x, y)], fill=int(255 * min(1, v)), width=max(1, int(wdt)))
            prev = (x, y)
    bell, arm = bell.resize((LW, LH), Image.BOX), arm.resize((LW, LH), Image.BOX)
    glow = Image.eval(Image.blend(bell, arm, 0.4).filter(ImageFilter.GaussianBlur(3)), lambda v: min(255, v * 2))
    out = Image.new("P", (LW, LH))
    bp, ap, gp, op = bell.load(), arm.load(), glow.load(), out.load()
    for y in range(LH):
        for x in range(LW):
            v, hue = max((bp[x, y] / 255, 1), (ap[x, y] / 255, 2))
            g = gp[x, y] / 255 * 0.5
            if g > v:
                v, hue = g, (1 if y < rim / SS + 3 else 0)
            op[x, y] = ramp_index(hue, min(1, v * 1.25), x, y)
    return out


def path(gi):
    """Pivot (logical, float) and angle (radians) at path tick gi."""
    p, f = divmod(gi, N)
    tt = f / N
    prog = (p + tt - 0.11 * math.sin(2 * math.pi * (tt - 0.05))) / K       # surge on contraction, glide after
    th = math.radians(TILT)
    ang = th + math.radians(WOBBLE) * math.sin(2 * math.pi * gi / (N * K) * 2)
    off = FROM + prog * (TO - FROM)
    x = GW / 2 + math.sin(th) * off + 3 * math.sin(2 * math.pi * prog * 1.5)
    y = GH / 2 - math.cos(th) * off
    return x, y, ang


def arr(name, ctype, vals, per=16):
    L = [f"static const {ctype} {name}[{len(vals)}] PROGMEM = {{"]
    L += ["  " + ", ".join(str(v) for v in vals[i:i + per]) + "," for i in range(0, len(vals), per)]
    return L + ["};"]


def main(assets, outdir):
    sheet = [shape(f / N) for f in range(N)]
    box = None
    for f in sheet:
        b = f.point(lambda v: 255 if v else 0).getbbox()
        box = b if box is None else (min(box[0], b[0]), min(box[1], b[1]), max(box[2], b[2]), max(box[3], b[3]))
    bx, by = box[0], box[1]
    bw, bh = (box[2] - bx + 1) // 2 * 2, box[3] - by          # even width: two pixels per byte
    bits = bytearray()
    for f in sheet:
        px = f.load()
        for y in range(by, by + bh):
            for x in range(bx, bx + bw, 2):
                bits.append(px[x, y] << 4 | (px[x + 1, y] if x + 1 < LW else 0))

    rim, amp, ten, val = [], [], [], []
    for f in range(N):
        t = f / N
        c, a, r, wave = pulse(t)
        rim.append(round((r + 1) * 256))                                      # tentacle roots: one row under the rim
        amp.append(round((1 - 0.5 * c) * 256))
        for k in range(9):
            x0 = CX + (k - 4) / 4.2 * a * 0.95
            length = (80 + 10 * math.sin(k * 2.3)) * (1 - 0.08 * c)
            ten += [round(x0 * 256), round(65536 / length)]
        for j in range(64):
            s = (j + 0.5) / 64
            val.append(min(255, round(255 * 1.25 * 0.95 * (1 - s) ** 0.8 * lum(s, wave))))
    pth = []
    for gi in range(N * K):
        x, y, ang = path(gi)
        pth += [round(x * 16), round(y * 16), round(math.cos(ang) * 4096), round(math.sin(ang) * 4096)]
    start = min(range(N * K), key=lambda g: abs(path(g)[0] - GW / 2) + abs(path(g)[1] - GH / 2))
    sin8 = [round(127 * math.sin(2 * math.pi * i / 256)) for i in range(256)]

    L = ["// sprite_jelly.h - GENERATED by tools/gen_jelly.py; do not edit.", REGEN,
         "// Include from jelly.cpp only (defines data). All tables PROGMEM: read with pgm_read_*.",
         "#pragma once", '#include "jelly.h"', "",
         f"static constexpr int16_t kJellyCanvasW = {LW}, kJellyCanvasH = {LH}, kJellyPivotX = {CX}, kJellyPivotY = {CY};",
         f"static constexpr int16_t kJellySheetX = {bx}, kJellySheetY = {by}, kJellySheetW = {bw}, kJellySheetH = {bh};   // crop box in the canvas",
         f"static constexpr uint16_t kJellyPath = {N * K}, kJellyPathStart = {start};   // ticks per crossing; tick 0 = mid screen",
         f"static constexpr int16_t kJellyPlankton = 14;", "",
         "// Additive colours: kJellyGlow[0] unused (transparent), 1..5 teal, 6..10 lavender, 11..15 pink.",
         *arr("kJellyGlow", "uint16_t", [f"0x{q565(c):04X}" for c in GLOW]),
         *arr("kJellyBg", "uint16_t", [f"0x{q565(c):04X}" for c in BG]),
         *arr("kJellySpark", "uint16_t", [f"0x{q565(c):04X}" for c in SPARK]),
         "// Sheet: kJellyFrames frames of kJellySheetW x kJellySheetH, 4 bits per pixel, high nibble first.",
         *arr("kJellyBits", "uint8_t", [f"0x{b:02X}" for b in bits], 24),
         "// Per frame: tentacle root row (Q8), sway scale (Q8), then 9 x {root x (Q8), 65536 / length}.",
         *arr("kJellyRim", "int16_t", rim), *arr("kJellyAmp", "uint16_t", amp),
         *arr("kJellyTen", "uint16_t", ten, 18),
         "// Per frame, 64 steps root to tip: tentacle brightness 0..255.",
         *arr("kJellyTenVal", "uint8_t", val, 32),
         "// Per path tick: pivot x, y (logical px, Q4), cos, sin of the tilt (Q12).",
         *arr("kJellyPathXYCS", "int16_t", pth, 16),
         *arr("kJellySin", "int8_t", sin8, 32),
         f"static_assert(sizeof kJellyBits == kJellyFrames * {bw // 2} * {bh}, \"kJellyFrames differs from tools/gen_jelly.py\");", ""]
    open(os.path.join(outdir, "sprite_jelly.h"), "w").write("\n".join(L))
    os.makedirs(assets, exist_ok=True)
    pal = [v for c in GLOW for v in c]
    sh = Image.new("P", (bw * N, bh))
    sh.putpalette(pal)
    for i, f in enumerate(sheet):
        sh.paste(f.crop((bx, by, bx + bw, by + bh)), (i * bw, 0))
    sh.save(os.path.join(assets, "sheet.png"))
    data = len(bits) + 2 * (len(rim) + len(amp) + len(ten) + len(pth)) + len(val) + 256 + 2 * 22
    print(f"sheet {N} x {bw}x{bh} at ({bx},{by}): {len(bits)} B; all tables {data} B; path start {start}", file=sys.stderr)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
