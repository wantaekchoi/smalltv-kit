#!/usr/bin/env python3
"""Bake the screen fonts, based on DOSGothic by Damheo Lee, 1 bit per pixel, into two headers in OUTDIR:

  font_clock.h  clock fonts (Font): glyphs "0123456789:-" at 16 px, drawn 6x (size 88) and 5x (size 76)
  font_ui.h     text fonts (FontU): one subset at 16 px, drawn 1x (kText16) and 2x (kText32)

  uv run --with pillow==13.0.0 tools/gen_font.py DOSGothic.ttf lib/core/src

The font is a 16 x 16 bitmap drawn as outlines; rendered at 16 px with anti-aliasing off it gives the
bitmap exactly (checked against its BDF for every glyph baked here), and the renderer only ever scales
it by whole numbers, so every stair stays square. Two text glyphs are drawn here (DRAWN).
Not part of the build: the generated headers are committed. The TTF (MIT, licenses/DOSGothic-MIT.txt)
comes from github.com/hurss/fonts ttf/DOSGothic.ttf and is not committed. Its Reserved Font Names
are not used for this subset: it is called "based on DOSGothic".
"""
import hashlib
import os
import sys
from PIL import Image, ImageDraw, ImageFont
PX, ASC = 16, 14               # the font's cell and baseline
CLOCK_SCALE = ((88, 6), (76, 5))   # screen-file size -> scale; the size numbers are kept for old screen files
CLOCK_CHARS = "0123456789:-"   # order is the Font.g index (render.cpp clockGlyphs)
TEXT_SCALE = (("kText16", 1, 5), ("kText32", 2, 6))   # name, scale, space px (16: a third of the cell; 32: what fits
                                                      # "12시간 비 없어요" in 240 px)
DIG = "0123456789"
# The strings drawn on the screen (the glyph set is their distinct characters, space excluded).
TEXTS = ["시간 비 없어요", "시부터 비", "시부터 눈", "시간 맞추는 중", "예보 없음", "와이파이 끊김", "예보 시간 전",
         "일월화수목금토", DIG, "./-°", "ABCDEFGHIJKLMNOPQRSTUVWXYZ",
         "smalltv-abcdef.local",   # mDNS name line of the IP banner
         ",%+:$"]                  # the feeds feature's numbers (relay/contract.py DEVICE_GLYPHS: keep the two in step)
# Drawn here, not taken from the font: U+00B0 (the font has none), a 4 x 4 ring on the digits' top rows; and the
# text minus, 4 px on a 6 px advance instead of the font's 6 on 8, so a forecast column's "-1/-10" (44 px) keeps
# clear of the next one's in 48 px columns. The clock keeps the font's dash.
DRAWN = {"°": ["", "", "", ".##..", "#..#.", "#..#.", ".##.."],
         "-": ["", "", "", "", "", "", "", ".####."]}
REGEN = "// Regenerate: uv run --with pillow==13.0.0 tools/gen_font.py DOSGothic.ttf lib/core/src"


def glyph(font, c, drawn=False):
    """16-row 1-bit image of c (list of strings of '#'/'.'), its advance being the image width. drawn: DRAWN first."""
    if drawn and c in DRAWN:
        rows = DRAWN[c] + [""] * (PX - len(DRAWN[c]))
        w = max(len(r) for r in rows)
        return [r.ljust(w, ".") for r in rows]
    w = round(font.getlength(c))
    im = Image.new("L", (w, PX), 0)
    d = ImageDraw.Draw(im)
    d.fontmode = "1"   # no anti-aliasing: the bitmap as drawn
    d.text((0, ASC), c, font=font, fill=255, anchor="ls")
    assert im.getbbox(), f"no glyph for {c!r}"
    return ["".join("#" if im.getpixel((x, y)) >= 128 else "." for x in range(w)) for y in range(PX)]


def pack(rows):
    out = bytearray()
    for r in rows:
        b = bytearray((len(r) + 7) // 8)
        for x, ch in enumerate(r):
            if ch == "#":
                b[x // 8] |= 0x80 >> (x % 8)
        out += b
    return out


def hexrows(bits):
    return ["  " + ", ".join(f"0x{b:02X}" for b in bits[i:i + 24]) + "," for i in range(0, len(bits), 24)]


def clock_fonts(font):
    gl = [glyph(font, c) for c in CLOCK_CHARS]
    inked = [y for g in gl for y in range(PX) if "#" in g[y]]
    top, bot = min(inked), max(inked) + 1          # every glyph cropped to the same rows
    colon = gl[10]
    xs = [x for r in colon for x, ch in enumerate(r) if ch == "#"]
    gl[10] = [r[min(xs) - 1:max(xs) + 2] for r in colon]   # the colon: its ink and one column either side
    bits, offs = bytearray(), []
    for g in gl:
        offs.append(len(bits))
        bits += pack(g[top:bot])
    cell = len(gl[0][0])
    L = [f"static const uint8_t kClockBits[{len(bits)}] PROGMEM = {{"] + hexrows(bits) + ["};"]
    for size, k in CLOCK_SCALE:
        L += [f"static const Glyph kClock{size}Glyphs[{len(gl)}] = {{"]
        L += [f"  {{{len(g[0]) * k}, {o}}},  // {c}" for c, g, o in zip(CLOCK_CHARS, gl, offs)]
        L += ["};", f"const Font kFontClock{size} = {{{(bot - top) * k}, {(ASC - top) * k}, {cell * k}, "
                    f"kClock{size}Glyphs, kClockBits, {k}}};"]
        print(f"kFontClock{size}: x{k} h={(bot - top) * k} cell={cell * k}", file=sys.stderr)
    print(f"kClockBits: {len(bits)} B", file=sys.stderr)
    return L + [""]


def text_fonts(font):
    chars = sorted({c for s in TEXTS for c in s if c != " "})   # code point order: textFind bisects
    glyphs, bits = [], bytearray()
    for c in chars:
        g = glyph(font, c, drawn=True)
        glyphs.append((ord(c), len(g[0]), len(bits)))
        bits += pack(g)
    L = [f"static const uint8_t kTextBits[{len(bits)}] PROGMEM = {{"] + hexrows(bits)
    L += ["};", f"static const GlyphU kTextGlyphs[{len(glyphs)}] PROGMEM = {{"]
    L += [f"  {{0x{cp:04X}, {w}, {off}}},  // {chr(cp)}" for cp, w, off in glyphs]
    L += ["};"]
    L += [f"const FontU {name} = {{{PX * k}, {ASC * k}, {len(glyphs)}, kTextGlyphs, kTextBits, {k}, {sp}}};" for name, k, sp in TEXT_SCALE]
    print(f"kText: {len(glyphs)} glyphs, bits={len(bits)} B, table={len(glyphs) * 8} B", file=sys.stderr)
    return L + [""]


def main(ttf, outdir):
    sha = hashlib.sha256(open(ttf, "rb").read()).hexdigest()
    font = ImageFont.truetype(ttf, PX)
    head = ["// Based on DOSGothic by Damheo Lee (MIT, licenses/DOSGothic-MIT.txt); a subset; U+00B0 and the text minus drawn by gen_font.py.",
            f"// TTF sha256 {sha}"]
    L = ["// font_clock.h - GENERATED by tools/gen_font.py; do not edit."] + head + [
        f"// Glyphs \"{CLOCK_CHARS}\" only, cropped to their common ink rows. 1 bit per pixel at 16 px, rows",
        "// byte-aligned, MSB first; Font.scale repeats each bit scale x scale. Glyph.w is the drawn width.",
        REGEN, "// Include from render.cpp only (defines data).", "#pragma once", '#include "render.h"', ""]
    L += clock_fonts(font)
    open(os.path.join(outdir, "font_clock.h"), "w").write("\n".join(L))
    L = ["// font_ui.h - GENERATED by tools/gen_font.py; do not edit."] + head + [
        "// Text subset: only the glyphs of the strings in tools/gen_font.py TEXTS. 1 bit per pixel at 16 px,",
        "// rows byte-aligned, MSB first, full 16-row cell; both fonts share it, FontU.scale times. Sorted by code point.",
        REGEN, "// Include from text.cpp only (defines data).", "#pragma once", '#include "text.h"', ""]
    L += text_fonts(font)
    open(os.path.join(outdir, "font_ui.h"), "w").write("\n".join(L))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
