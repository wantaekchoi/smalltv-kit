# PlatformIO extra script: LOC_LAT_E6/LOC_LON_E6 from location.env (LAT, LON in decimal degrees)
# and GIT_REV (short hash, "+" suffix when the tree is dirty). Errors never echo the values.
# FW_SEQ (HEAD commit time, `git log -1 --no-show-signature --format=%ct`) is the LAN update seq (kit ADR-0003).
# FW_BOARD is the env's custom_board: /api/diag "board", and POST /update takes only an X-Board equal to it.
import os, subprocess, sys
from decimal import Decimal, InvalidOperation
Import("env")  # noqa: F821

def fail(msg):
    sys.stderr.write("build_info.py: %s\n" % msg)
    env.Exit(1)  # noqa: F821

root = env["PROJECT_DIR"]  # noqa: F821
path = os.path.join(root, "location.env")
if not os.path.isfile(path):
    fail("location.env is missing (create it with LAT= and LON= in decimal degrees)")
vals = {}
with open(path, encoding="utf-8") as f:
    for line in f:
        k, _, v = line.rstrip("\r\n").partition("=")
        if k in ("LAT", "LON"):
            vals[k] = v.strip()

def e6(key, lim):
    try:
        n = int((Decimal(vals[key]) * 1000000).to_integral_value())
    except (KeyError, InvalidOperation):
        fail("location.env: %s is missing or not a decimal number" % key)
    if abs(n) > lim * 1000000:
        fail("location.env: %s is out of range" % key)
    return n

lat, lon = e6("LAT", 90), e6("LON", 180)

def git(*a):
    return subprocess.run(("git",) + a, cwd=root, capture_output=True, text=True).stdout.strip()

rev = git("rev-parse", "--short", "HEAD") or "unknown"
if git("status", "--porcelain", "--untracked-files=no"):
    rev += "+"
seq = git("log", "-1", "--no-show-signature", "--format=%ct")
if not seq.isdigit() or not 0 < int(seq) < 2**32:
    fail("FW_SEQ needs a git checkout (the HEAD commit time)")
# A "-first" image is the stepping stone before the full image of the same commit (ADR-0006, lan-update.sh). One less,
# so the full image after it is still newer and the device takes it (11-22: equal seq answered 403 "seq").
if env["PIOENV"].endswith("-first"):  # noqa: F821
    seq = str(int(seq) - 1)

env.Append(CPPDEFINES=[  # noqa: F821
    ("LOC_LAT_E6", lat), ("LOC_LON_E6", lon), ("GIT_REV", env.StringifyMacro(rev)),  # noqa: F821
    ("FW_SEQ", int(seq)), ("FW_BOARD", env.StringifyMacro(env.GetProjectOption("custom_board")))])  # noqa: F821
