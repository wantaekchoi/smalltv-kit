#!/usr/bin/env python3
"""Rewrite the answers in test/data/rain_vectors.csv from its inputs, keeping the # lines.

  python3 tools/gen_rain_vectors.py test/data/rain_vectors.csv

The rule of rain.h (ADR-0009), written again here on purpose: answers taken from rain.cpp would prove nothing.
"""
import sys

HOURS, NONE, LIMIT = 12, 255, 50


def answer(hp_n, hp_hour, first, now, age_min, hp):
    pct, hour = [], []
    if hp_hour < 24:
        if now:
            gone = max(now - first, 0) // 3600
        else:
            gone = 0 if age_min == 65535 else age_min // 60
        for i in range(gone, min(hp_n, HOURS)):
            pct.append(min(hp[i], 100) if hp[i] != NONE else NONE)
            hour.append((hp_hour + i) % 24)
    n = len(pct)
    hot = [h for p, h in zip(pct, hour) if p != NONE and p >= LIMIT]
    clear = pct.index(NONE) if NONE in pct else n
    msg, start = (1, hot[0]) if hot else (0 if clear else 2, 0)
    bars = [0 if p == NONE else max(2, 44 * p // 100) for p in pct]
    pad = [0] * (HOURS - n)
    return [n] + pct + pad + hour + pad + [msg, start, clear] + bars + pad


def main(path):
    out = []
    for line in open(path):
        if line.startswith("#"):
            out.append(line)
            continue
        f = [int(x) for x in line.split()]
        out.append(" ".join(map(str, f[:17] + answer(f[0], f[1], f[2], f[3], f[4], f[5:17]))) + "\n")
    open(path, "w").writelines(out)


if __name__ == "__main__":
    main(sys.argv[1])
