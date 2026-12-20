#!/usr/bin/env bash
# make_manifest.py reads the image's rev and seq from the project that built it: the kit itself, or the personal repo
# above it when SMALLTV_PROJECT is set (docs/make/personal.md). 2026-11-22 .66: a personal build was checked against
# the kit's HEAD and refused. Fake project repo + fake image; no device, no network.
set -u
cd "$(dirname "$0")/.."
T=$(mktemp -d "${TMPDIR:-/tmp}/manifest.XXXXXX") && [ -d "$T" ] || { echo "mktemp failed"; exit 1; }   # an empty T would init and commit in the kit
trap 'rm -rf "$T"' EXIT
git -C "$T" init -q && git -C "$T" -c user.name=t -c user.email=t@t commit -q --allow-empty -m p
rev=$(git -C "$T" rev-parse --short HEAD)
B="$T/.pio/build/$(ls boards | head -1)"; mkdir -p "$B"   # any board in boards/ (no board names outside it: boundary.sh)
printf '\xe9fake-image %s\0tail' "$rev" > "$B/firmware.bin"
f=0
SMALLTV_PROJECT="$T" python3 tools/make_manifest.py "$B/firmware.bin" 2>/dev/null && [ -s "$B/firmware.manifest" ] \
  || { echo "FAIL: personal build not taken with SMALLTV_PROJECT"; f=1; }
rm -f "$B/firmware.manifest"
python3 tools/make_manifest.py "$B/firmware.bin" 2>/dev/null && { echo "FAIL: personal build taken against the kit's HEAD"; f=1; }
[ $f = 0 ] && echo "manifest selftest ok"; exit $f
