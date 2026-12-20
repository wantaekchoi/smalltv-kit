#!/bin/sh
# Build and install the current commit over the LAN (ADR-0010), then confirm the new seq.
#   ENV_NAME=<env> scripts/lan-update.sh [--tamper] [--limit-rate R] [--other-board] HOST
# HOST is the device address (no default). From a clean HEAD: pio run -e $ENV_NAME, gate.sh pre,
# tools/make_manifest.py, then POST /update with X-SmallTV: 1 and X-Manifest.
# The image must fit what the running firmware takes: /api/diag "bin_max", or for a firmware without it the
# board's kFirstInstallMax when it has one, else its kBinMax. That cap is right for an SD Pro on the old 0x100000
# layout; on any other old firmware (an Ultra) it is only stricter: install <board>-first, then the full image. Over it
# stops before the upload and names the env that fits (<board>-first).
# A 4xx is a refusal: prints fw_seq, up and upd_last from /api/diag (the device must still run the old
# firmware without having restarted) and exits 2. Any other result (200, 5xx, or no answer at all: the
# device may restart before its 200 arrives) after the whole image was sent: the device may be copying
# the new image, so it says not to unplug and polls /api/diag for up to 90 s. Exit 0 only when fw_seq
# is the new seq; the same fw_seq means not installed; no answer within 90 s exits 3: wait before
# touching power.
# Exit: 0 installed (or --tamper refused as it should be), 2 refused (4xx), 3 no answer within 90 s,
# 1 anything else (usage, board check, dirty tree, build, gate, cut-short upload, not installed).
#   --tamper        upload a copy with one byte flipped in the middle, under the manifest of the real
#                   image: passes (exit 0) only when the device answers hash, keeps its fw_seq and did
#                   not restart.
#   --limit-rate R  curl --limit-rate (e.g. 20k: about 20 s for the image, time to cut the power).
#   --other-board   send even when /api/diag "board" is not this env's board (ENV_NAME up to the first "-"),
#                   or is missing (firmware older than the board check). Without it either one stops here,
#                   before the build. X-Board is this env's board, or with this flag the device's own
#                   (a device with the check refuses any other: "board").
# The manifest is never printed; curl sends it in the header.
# SMALLTV_PROJECT=<absolute dir>: build and take the commit from that project instead of the kit (a personal project
# with the kit in a subdirectory, docs/make/personal.md).
set -u
cd "$(dirname "$0")/.." || exit 1
# Under a proxying sandbox (Claude Code) direct LAN connects are refused; send the device traffic
# through the proxy too. No proxy in the environment = nothing changes.
if [ -n "${HTTP_PROXY:-}${http_proxy:-}" ]; then export no_proxy= NO_PROXY=; fi
TAMPER=0; RATE=""; OTHER=0
while [ $# -gt 0 ]; do
  case "$1" in
    --tamper) TAMPER=1; shift ;;
    --other-board) OTHER=1; shift ;;
    --limit-rate) [ $# -ge 2 ] || { echo "--limit-rate needs a value"; exit 1; }; RATE=$2; shift 2 ;;
    -*) echo "unknown option $1"; exit 1 ;;
    *) break ;;
  esac
done
[ $# -eq 1 ] || { echo "usage: $0 [--tamper] [--limit-rate R] [--other-board] HOST   (HOST is required)"; exit 1; }
HOST=$1
[ -n "${ENV_NAME:-}" ] || { echo "ENV_NAME is required (the device's platformio.ini env)"; exit 1; }; export ENV_NAME
P=${SMALLTV_PROJECT:-.}
BIN=$P/.pio/build/$ENV_NAME/firmware.bin
export BUILD_DIR=$P/.pio/build/$ENV_NAME   # gate.sh pre
BOARD=${ENV_NAME%%-*}   # the build's custom_board (gate.sh, make_manifest.py: same rule)

# Prints "fw_seq up upd_last" from /api/diag, or nothing when the device does not answer.
# DIAG_KEY=k: that key alone ("-" when the firmware has none).
diag() {
  curl -s --max-time 3 "http://$HOST/api/diag" | python3 -I -c '
import json, sys
try: d = json.load(sys.stdin)
except Exception: sys.exit(0)
if sys.argv[1:]: print(d.get(sys.argv[1]) or "-")
else: print(d.get("fw_seq", "?"), d.get("up", "?"), d.get("upd_last", "?"))' ${DIAG_KEY:-}
}

bconst() {   # board.h constant $1 of this env's board, decimal; empty when there is none
  v=$(sed -nE "s/^[[:space:]]*static constexpr uint32_t $1[[:space:]]*=[[:space:]]*(0x[0-9A-Fa-f]+|[0-9]+)[[:space:]]*;.*/\1/p" "boards/$BOARD/board.h" 2>/dev/null | head -n1)
  [ -n "$v" ] && echo $((v))
}

DB=$(DIAG_KEY=board diag); XB=$BOARD
[ -n "$DB" ] || { echo "no /api/diag answer from $HOST"; exit 1; }
if [ "$DB" != "$BOARD" ]; then
  if [ "$DB" = - ]; then why="its /api/diag has no \"board\" (firmware older than the board check), so it cannot say which board it is"
  else why="it reports board $DB"; fi
  if [ $OTHER = 0 ]; then
    echo "refused: $HOST is not known to be a $BOARD: $why. ENV_NAME=$ENV_NAME builds for $BOARD."
    echo "Use the env of that device, or pass --other-board if you are sure it is a $BOARD."; exit 1
  fi
  echo "--other-board: sending a $BOARD build although $why"
  [ "$DB" = - ] || XB=$DB   # a device with the check takes only its own board name: the override must say it
fi

[ -z "$(git -C "$P" status --porcelain --untracked-files=no)" ] || { echo "working tree is dirty; commit first (seq is the commit time)"; exit 1; }
SEQ=$(git -C "$P" log -1 --no-show-signature --format=%ct)

set -- $(diag)
[ $# -eq 3 ] || { echo "no /api/diag answer from $HOST"; exit 1; }
echo "device: fw_seq $1 up $2 s; this commit: seq $SEQ"
SEQ0=$1; UP0=$2
if [ $TAMPER = 1 ] && [ "$SEQ" -le "$SEQ0" ] 2>/dev/null; then
  echo "--tamper needs a commit newer than the device (seq $SEQ <= fw_seq $SEQ0 would be refused as seq first)"; exit 1
fi

pio run -d "$P" -e "$ENV_NAME" -s >/dev/null 2>&1 || { echo "build failed (pio run -e $ENV_NAME)"; exit 1; }
scripts/gate.sh pre >/dev/null 2>&1 || { scripts/gate.sh pre; exit 1; }
scripts/gate.sh pre | grep -E '^(sizes|first install):'
IMG=$(wc -c < "$BIN" | tr -d ' ')
CAP=$(DIAG_KEY=bin_max diag)
if [ "$CAP" = - ] || [ -z "$CAP" ]; then
  CAP=$(bconst kFirstInstallMax); why="its /api/diag has no bin_max (firmware before 2026-11-21)"
  if [ -n "$CAP" ]; then why="$why, so it may be on the old layout (SD Pro): the board's kFirstInstallMax; -first, then the full image"
  else CAP=$(bconst kBinMax); why="$why: the board's kBinMax"; fi
else why="its /api/diag bin_max"; fi
[ -n "$CAP" ] || { echo "cannot read kBinMax from boards/$BOARD/board.h"; exit 1; }
echo "device takes up to $CAP B ($why); image $IMG B"
if [ "$IMG" -gt "$CAP" ]; then
  echo "refused: the image is $((IMG - CAP)) B over what $HOST takes. Nothing was sent."
  case "$ENV_NAME" in
    *-first) echo "Leave out more features in [env:$ENV_NAME] (platformio.ini)." ;;
    *) [ -n "$(bconst kFirstInstallMax)" ] && echo "Install the first-install image first: ENV_NAME=$BOARD-first $0 $HOST, then ENV_NAME=$ENV_NAME again for the rest." ;;
  esac
  exit 1
fi
M=$(tools/make_manifest.py "$BIN") || exit 1

TMP=$(mktemp -d "${TMPDIR:-/tmp}/lan.XXXXXX") || exit 1; trap 'rm -rf "$TMP"' EXIT
F=$BIN
if [ $TAMPER = 1 ]; then
  F=$TMP/firmware.bin
  python3 -I -c '
import sys
b = bytearray(open(sys.argv[1], "rb").read()); b[len(b) // 2] ^= 0xFF
open(sys.argv[2], "wb").write(b)' "$BIN" "$F" || exit 1
  echo "tamper: one byte flipped at offset $(( $(wc -c < "$BIN") / 2 ))"
fi

code=$(curl -sS --max-time 600 ${RATE:+--limit-rate "$RATE"} -o "$TMP/body" -w '%{http_code} %{size_upload}' \
  -H 'X-SmallTV: 1' -H "X-Manifest: $M" -H "X-Board: $XB" -F "firmware=@$F" "http://$HOST/update" 2>"$TMP/err")
unset M
set -- $code; CODE=${1:-000}; SENT=${2:-0}; SENT=${SENT%.*}
SIZE=$(wc -c < "$F" | tr -d ' ')
cat "$TMP/err"; tail -c 300 "$TMP/body" 2>/dev/null; echo
echo "HTTP $CODE, $SENT bytes sent (image $SIZE)"
case $CODE in
  4??)
    sleep 1
    set -- $(diag)
    [ $# -eq 3 ] || { echo "after: no /api/diag answer"; exit 1; }
    echo "after: fw_seq $1 up $2 s upd_last $3"
    # --tamper passes when the device refused with hash, kept its firmware and did not restart.
    if [ $TAMPER = 1 ] && [ "$3" = hash ] && [ "$1" = "$SEQ0" ] && [ "$2" -ge "$UP0" ] 2>/dev/null; then
      echo "tamper: refused, still running"; exit 0
    fi
    exit 2 ;;
esac
if [ "$SENT" -lt "$SIZE" ] 2>/dev/null; then
  # The device cannot have the whole image, so it committed nothing.
  sleep 1
  set -- $(diag)
  echo "upload cut short: not installed (after: ${1:-no answer} ${2:+up $2 s} ${3:+upd_last $3})"
  exit 1
fi

echo "DO NOT UNPLUG the device: it may be copying the new image. Waiting up to 90 s for it to answer."
end=$(( $(date +%s) + 90 ))
while [ "$(date +%s)" -lt $end ]; do
  sleep 3
  set -- $(diag)
  [ $# -eq 3 ] || continue
  if [ "$1" = "$SEQ" ]; then
    echo "installed: fw_seq $1 up $2 s"
    [ $TAMPER = 0 ] || { echo "tamper: the device accepted a changed image"; exit 1; }
    exit 0
  fi
  if [ "$1" = "$SEQ0" ]; then
    echo "not installed: the old firmware is still running (fw_seq $1 up $2 s upd_last $3)"; exit 1
  fi
  echo "unexpected fw_seq $1 (expected $SEQ; was $SEQ0), up $2 s upd_last $3"; exit 1
done
echo "no /api/diag answer within 90 s. DO NOT UNPLUG yet: the device may still be copying. Leave the power on for a few more minutes, then check http://$HOST/api/diag before touching the power."
exit 3
