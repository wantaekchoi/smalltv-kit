#!/usr/bin/env python3
"""The sizes table in docs/reference/budgets.ko.md ("지금 크기"): static RAM, IRAM and image of each env, from the `sizes:` line
of scripts/gate.sh pre on the images `make boards` built. stdlib only.
  python3 scripts/budgets.py [--check] ENV...    rewrite the table between the generated:sizes markers, or with --check
                                                  fail when it differs beyond the build's jitter (RAM_SLACK_B, BIN_SLACK_KIB)
  python3 scripts/budgets.py --selftest"""
import os, pathlib, re, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DOC = ROOT / "docs/reference/budgets.ko.md"
BEGIN, END = "<!-- generated:sizes -->", "<!-- /generated:sizes -->"
SIZES = re.compile(r"sizes: iram=(\d+)/(\d+) data\+rodata\+bss=(\d+)/(\d+) bin=(\d+)/(\d+)")
SIZES32 = re.compile(r"sizes: bin=(\d+)/(\d+) \(ESP32\)")   # an ESP32 board gates only its image size
SAVED = ROOT / ".pio" / "gate"   # make boards writes each env's gate output here: outside .pio/build, which PlatformIO wipes whole when its project checksum changes


def kib(n):
    return -(-n // 1024)   # rounded up: the image varies by a few bytes with the build's text


def row(env, line):
    m = SIZES.search(line)
    if not m:
        m32 = SIZES32.search(line)
        if m32:
            binb, bmax = map(int, m32.groups())
            return "| `%s` | — | — | %d / %d KiB |" % (env, kib(binb), bmax // 1024)
        raise SystemExit("budgets: no 'sizes:' line for %s" % env)
    iram, imax, ram, rmax, binb, bmax = map(int, m.groups())
    return "| `%s` | %s / %s B | %s / %s B | %d / %d KiB |" % (env, f"{ram:,}", f"{rmax:,}", f"{iram:,}", f"{imax:,}", kib(binb), bmax // 1024)


def table(rows):
    return "\n".join(["| env | 정적 RAM | IRAM | 이미지 |", "|---|---|---|---|"] + rows)


def gate(env):
    saved, image = SAVED / (env + ".txt"), ROOT / ".pio" / "build" / env / "firmware.bin"
    if saved.exists() and not (image.exists() and image.stat().st_mtime > saved.stat().st_mtime):   # an image newer than the saved gate output: gate it again
        return saved.read_text(encoding="utf-8")
    r = subprocess.run(["scripts/gate.sh", "pre"], cwd=ROOT, env=dict(os.environ, ENV_NAME=env), capture_output=True, text=True)
    if r.returncode:
        raise SystemExit("budgets: gate.sh pre failed for %s (run make boards first):\n%s" % (env, r.stdout[-400:] + r.stderr[-400:]))
    return r.stdout


RAM_SLACK_B, BIN_SLACK_KIB = 64, 1   # the build's own text moves RAM by up to 12 B between two clean CI builds (12-21)


def same(a, b):
    """Two tables that differ only by the build's jitter: every number within its slack, the rest equal."""
    la, lb = a.splitlines(), b.splitlines()
    if len(la) != len(lb):
        return False
    for x, y in zip(la, lb):
        nx, ny = re.findall(r"[\d,]+(?= / )", x), re.findall(r"[\d,]+(?= / )", y)
        if re.sub(r"[\d,]+(?= / )", "#", x) != re.sub(r"[\d,]+(?= / )", "#", y) or len(nx) != len(ny):
            return False
        for i, (u, v) in enumerate(zip(nx, ny)):
            slack = BIN_SLACK_KIB if i == len(nx) - 1 else RAM_SLACK_B
            if abs(int(u.replace(",", "")) - int(v.replace(",", ""))) > slack:
                return False
    return True


def splice(text, tbl):
    a, b = text.index(BEGIN) + len(BEGIN), text.index(END)
    return text[:a] + "\n" + tbl + "\n" + text[b:]


def main(argv):
    check = "--check" in argv
    envs = [a for a in argv if not a.startswith("--")]
    if not envs:
        raise SystemExit("budgets: no env given")
    new = splice(DOC.read_text(encoding="utf-8"), table([row(e, gate(e)) for e in envs]))
    if check:
        old = DOC.read_text(encoding="utf-8")
        cut = lambda t: t[t.index(BEGIN):t.index(END)]
        if old[:old.index(BEGIN)] != new[:new.index(BEGIN)] or not same(cut(old), cut(new)):
            raise SystemExit("budgets: docs/reference/budgets.ko.md differs from the gate output (make budgets)")
        print("budgets: ok")
    else:
        DOC.write_text(new, encoding="utf-8")
        print("budgets: written")


def selftest():
    line = "sizes: iram=28707/32768 data+rodata+bss=48092/49152 bin=552208/1000000"
    assert row("e", line) == "| `e` | 48,092 / 49,152 B | 28,707 / 32,768 B | 540 / 976 KiB |", row("e", line)
    assert row("c2", "sizes: bin=715420/778240 (ESP32)") == "| `c2` | — | — | 699 / 760 KiB |", row("c2", "sizes: bin=715420/778240 (ESP32)")
    t = "| `e` | 46,840 / 49,152 B | 28,707 / 32,768 B | 453 / 976 KiB |"
    assert same(t, t.replace("46,840", "46,828"))                       # CI's own jitter between two clean builds
    assert not same(t, t.replace("46,840", "46,940"))                   # 100 B is a change, not jitter
    assert not same(t, t.replace("453 / 976", "455 / 976"))             # 2 KiB of image is a change
    assert not same(t, t.replace("/ 49,152", "/ 49,153"))               # a limit is not jitter: equal below the slack too
    assert not same(t, t.replace("`e`", "`f`"))
    t = "a\n%s\nold\n%s\nb\n" % (BEGIN, END)
    assert splice(t, "X") == "a\n%s\nX\n%s\nb\n" % (BEGIN, END)
    assert splice(splice(t, "X"), "X") == splice(t, "X")   # writing twice changes nothing
    try:
        row("e", "no line")
        raise AssertionError("a missing sizes line must stop")
    except SystemExit:
        pass
    print("budgets selftest ok")


if __name__ == "__main__":
    selftest() if sys.argv[1:] == ["--selftest"] else main(sys.argv[1:])
