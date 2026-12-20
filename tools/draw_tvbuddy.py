#!/usr/bin/env python3
"""Draw the TV buddy sprite poses in code and write them to assets/tvbuddy/*.png.

  uv run --with pillow==13.0.0 tools/draw_tvbuddy.py assets/tvbuddy

The TV buddy is a small walking CRT television: a boxy cabinet, a dark screen with a pixel face lit in the cabinet
colour, two knobs at the right, rabbit-ear antennas, stubby legs, and arms that come out for the wave, the surprise and the jump. Every pixel comes from the shapes below
(no outside image, font or generated picture), so the art is this repository's own (MIT). Each pose is a 36 x 36 grid
of 3 values (0 transparent, 1 body, 2 line), written as a 256 x 256 RGBA PNG laid out so that tools/gen_sprite.py
(CROP, PX) reads the same grid back; main() checks that. Pose names and meanings are the ones gen_sprite.py and
companion.cpp companionPlace use: idle_00/01/02 (stand, bob down 1 px, blink), hover_01 (wave, an antenna tipped),
click_01 (surprised, arms out, antennas wide), excited_03 (the jump, arms up).
"""
import os
import sys
from PIL import Image

import gen_sprite as gs

N = gs.PX
BODY, LINE = (0xF0, 0xA0, 0x40, 255), (0x3C, 0x5A, 0xA8, 255)   # same colours as companion.cpp COMPANION_BODY/LINE_RGB


def blob(g, inside, fill=1):
    """Fill the cells where inside(x, y) holds; the cells at its edge become line."""
    m = {(x, y) for y in range(N) for x in range(N) if inside(x, y)}
    for x, y in m:
        edge = any((x + dx, y + dy) not in m for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
        g[y][x] = 2 if edge else fill


def ellipse(cx, cy, rx, ry):
    return lambda x, y: ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1.0


def box(x0, y0, x1, y1, r=1.5):
    """Rounded box, corners cut by radius r (inclusive bounds)."""
    def inside(x, y):
        if not (x0 <= x <= x1 and y0 <= y <= y1):
            return False
        qx = max(x0 + r - x, x - (x1 - r), 0)
        qy = max(y0 + r - y, y - (y1 - r), 0)
        return qx * qx + qy * qy <= r * r + 0.5
    return inside


def line(g, x0, y0, x1, y1, r2=1.2):
    """A thick stroke from (x0, y0) to (x1, y1), its edge cells line."""
    pts = [(x0 + (x1 - x0) * i / 8, y0 + (y1 - y0) * i / 8) for i in range(9)]
    blob(g, lambda x, y: any((x - px) ** 2 + (y - py) ** 2 <= r2 for px, py in pts))


def pose(name):
    g = [[0] * N for _ in range(N)]
    lift = 2 if name == "excited_03" else 0          # the jump: feet off the ground
    sink = 1 if name == "idle_01" else 0             # the bob: cabinet and antennas 1 px lower
    ty = 13 + sink - lift                            # cabinet top row (rows ty..ty+16, cols 5..30)
    fy = 34 - lift                                   # feet row

    # Legs and feet.
    for x0 in (11, 20):
        blob(g, box(x0 + 1, ty + 15, x0 + 3, fy, 0.5))
        blob(g, box(x0, fy - 1, x0 + 5, fy, 0.8))
    # Arms from the cabinet sides, only when it does something: (shoulder x, hand dx, hand dy) per arm.
    arms = {"hover_01": ((30, 4, -7),),                    # right hand up: a wave
            "click_01": ((5, -5, 0), (30, 5, 0)),          # both out: surprised
            "excited_03": ((5, -4, -6), (30, 4, -6))}      # both up: hooray
    for sx, hx, hy in arms.get(name, ()):
        line(g, sx, ty + 8, sx + hx, ty + 8 + hy)
    # Antennas: a base on the cabinet, two rods, a ball at each tip.
    tips = {"hover_01": ((12, ty - 7), (27, ty - 5)),     # one ear tipped
            "click_01": ((8, ty - 5), (28, ty - 5))}      # both wide
    for ex, ey in tips.get(name, ((12, ty - 7), (24, ty - 7))):
        bx = 17 if ex < 18 else 19
        for i in range(9):
            g[round(ty - 1 + (ey - ty + 1) * i / 8)][round(bx + (ex - bx) * i / 8)] = 2
        blob(g, ellipse(ex, ey, 1.6, 1.6))
    blob(g, ellipse(18, ty, 3.2, 2.2))
    # Cabinet, then the screen and the knobs on it.
    blob(g, box(5, ty, 30, ty + 16, 2.5))
    sy = ty + 3                                      # screen rows sy..sy+10, cols 8..23
    for y in range(N):
        for x in range(N):
            if box(8, sy, 23, sy + 10, 2)(x, y):
                g[y][x] = 2
    for ky in (ty + 5, ty + 10):
        blob(g, ellipse(27, ky, 1.6, 1.6))
    for x in (26, 27, 28):
        g[ty + 13][x] = 2
    # The face, lit in the body colour on the screen.
    lit = []
    if name == "idle_02":                            # blink: a short line each
        lit += [(x, sy + 4) for x in (10, 11, 12, 19, 20, 21)]
    elif name == "excited_03":                       # happy eyes ^ ^
        lit += [(10, sy + 4), (11, sy + 3), (12, sy + 4), (19, sy + 4), (20, sy + 3), (21, sy + 4)]
    else:
        lit += [(x, y) for x in (11, 12, 19, 20) for y in (sy + 3, sy + 4)]
    if name == "click_01":                           # mouth: an O
        lit += [(15, sy + 6), (16, sy + 6), (14, sy + 7), (17, sy + 7), (15, sy + 8), (16, sy + 8)]
    elif name in ("hover_01", "excited_03"):         # mouth: a wide open smile
        lit += [(x, sy + 6) for x in range(13, 19)] + [(x, sy + 7) for x in range(14, 18)]
    else:                                            # mouth: a small smile
        lit += [(13, sy + 6), (18, sy + 6)] + [(x, sy + 7) for x in range(14, 18)]
    for x, y in lit:
        g[y][x] = 1
    return g


def write(g, path):
    im = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    x0, y0, x1, y1 = gs.CROP
    s = (x1 - x0) / N
    for y in range(N):
        for x in range(N):
            if g[y][x]:
                im.paste(BODY if g[y][x] == 1 else LINE,
                         (x0 + round(x * s), y0 + round(y * s), x0 + round((x + 1) * s), y0 + round((y + 1) * s)))
    im.save(path)


def main(outdir):
    os.makedirs(outdir, exist_ok=True)
    for n in gs.POSES:
        g = pose(n)
        p = os.path.join(outdir, n + ".png")
        write(g, p)
        bits = gs.frame_bits(p)   # the round trip gen_sprite.py makes must give back this grid
        back = [[(bits[y * (N // 4) + x // 4] >> (6 - 2 * (x % 4))) & 3 for x in range(N)] for y in range(N)]
        assert back == g, n
        print(n)
        for row in g:
            print("".join(" .#"[v] for v in row).rstrip())


if __name__ == "__main__":
    main(sys.argv[1])
