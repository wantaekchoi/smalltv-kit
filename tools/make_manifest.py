#!/usr/bin/env python3
"""Print the base64 X-Manifest for a firmware image (ADR-0010).

    tools/make_manifest.py BIN

BIN is .pio/build/<env>/firmware.bin (required: the board comes from <env>). seq is the HEAD commit time
(`git log -1 --no-show-signature --format=%ct`), the same FW_SEQ tools/build_info.py builds in. Refuses a dirty tree, an image over BIN_MAX and an image
that was not built from this HEAD (its GIT_REV string must be in the image, without the "+" a
dirty build gets). Only the manifest goes to stdout. firmware.manifest next to BIN gets the same line and,
on line 2, the board (env up to the first "-"; the device's X-Board check and /api/diag "board"), for the
browser form at GET /update.
"""
import base64, hashlib, os, re, struct, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAGIC, FMT = 0x34565453, 2


def board_of(path):
    """The board that built path (.pio/build/<env>/firmware.bin): env up to the first "-"."""
    return os.path.basename(os.path.dirname(os.path.abspath(path))).split("-")[0]


def board_bin_max(path):
    """board::kBinMax of the board that built path, read from boards/<board>/board.h: the only copy
    (H4, as scripts/gate.sh)."""
    board = board_of(path)
    try:
        with open(os.path.join(ROOT, "boards", board, "board.h"), encoding="utf-8") as f:
            m = re.search(r"^[ \t]*static constexpr uint32_t kBinMax[ \t]*=[ \t]*(0x[0-9A-Fa-f]+|[0-9]+)[ \t]*;", f.read(), re.M)
    except OSError:
        m = None
    if not m:
        fail("cannot read kBinMax from boards/%s/board.h" % board)
    return int(m.group(1), 0)


def fail(msg):
    sys.stderr.write("make_manifest: %s\n" % msg)
    sys.exit(1)


def git(*a):
    # The rev and seq the image was built with come from the project's commit (tools/build_info.py: PROJECT_DIR), which
    # is the personal repo when the kit sits under it (SMALLTV_PROJECT, docs/make/personal.md), else the kit's HEAD.
    r = subprocess.run(("git",) + a, cwd=os.environ.get("SMALLTV_PROJECT") or ROOT, capture_output=True, text=True)
    if r.returncode != 0:
        fail("git %s failed" % a[0])
    return r.stdout.strip()


def main():
    if len(sys.argv) != 2 or sys.argv[1].startswith("-"):
        fail("usage: make_manifest.py .pio/build/<env>/firmware.bin")
    path = sys.argv[1]
    env = os.path.basename(os.path.dirname(os.path.abspath(path)))
    if git("status", "--porcelain", "--untracked-files=no"):
        fail("working tree is dirty; commit first (seq is the commit time)")
    rev, seq = git("rev-parse", "--short", "HEAD"), int(git("log", "-1", "--no-show-signature", "--format=%ct"))
    try:
        with open(path, "rb") as f:
            img = f.read()
    except OSError:
        fail("cannot read %s (build first: pio run -e %s)" % (path, env))
    if not img or img[0] != 0xE9:
        fail("%s is not a raw ESP8266 image" % path)
    bin_max = board_bin_max(path)
    if len(img) > bin_max:
        fail("%s is %d bytes, over BIN_MAX %d" % (path, len(img), bin_max))
    if (rev + "\0").encode() not in img:
        fail("%s was not built from HEAD %s (rebuild: pio run -e %s)" % (path, rev, env))
    m = base64.b64encode(struct.pack("<4I32sI", MAGIC, FMT, seq, len(img), hashlib.sha256(img).digest(), 0)).decode()
    with open(os.path.join(os.path.dirname(path), "firmware.manifest"), "w", encoding="ascii") as f:
        f.write(m + "\n" + board_of(path) + "\n")
    print(m)


if __name__ == "__main__":
    main()
