#!/bin/sh
# Self-test for scripts/lan-update.sh: runs a copy in a temp tree with fake curl (canned /api/diag before and
# after the POST /update, canned POST answer), git, pio, sleep, date (each call 10 s later), gate.sh and
# make_manifest.py. Covers the board check and the exit codes: 0 installed, 2 refused, 3 no answer, 1 the rest.
# No device, no build.
set -u
cd "$(dirname "$0")/.." || exit 1
T=$(mktemp -d "${TMPDIR:-/tmp}/lanup.XXXXXX") || exit 1; trap 'rm -rf "$T"' EXIT
R=$T/repo; B=$T/bin
mkdir -p "$R/scripts" "$R/tools" "$R/.pio/build/zz_board_a-x" "$B"
mkdir -p "$R/boards/zz_board_a"
printf 'static constexpr uint32_t kBinMax = 1000000;\n' > "$R/boards/zz_board_a/board.h"
cp scripts/lan-update.sh "$R/scripts/"
printf '#!/bin/sh\necho "sizes: fake"\n' > "$R/scripts/gate.sh"
printf '#!/bin/sh\necho fake-manifest\n' > "$R/tools/make_manifest.py"
head -c 100 /dev/zero > "$R/.pio/build/zz_board_a-x/firmware.bin"
cat > "$B/curl" <<'EOF'
#!/bin/sh
case "$*" in
  */update*) touch "$FAKE_DIR/posted"; printf '%s' "$FAKE_POST" ;;
  *) if [ -f "$FAKE_DIR/posted" ]; then printf '%s' "$FAKE_AFTER"; else printf '%s' "$FAKE_DIAG"; fi ;;
esac
EOF
cat > "$B/git" <<'EOF'
#!/bin/sh
[ "$1" = -C ] && shift 2
case "$1" in status) [ -n "${FAKE_DIRTY:-}" ] && echo " M x" ;; log) echo 100 ;; esac
exit 0
EOF
cat > "$B/date" <<'EOF'
#!/bin/sh
n=$(( $(cat "$FAKE_DIR/clock" 2>/dev/null || echo 0) + 10 )); echo $n > "$FAKE_DIR/clock"; echo $n
EOF
printf '#!/bin/sh\nexit 0\n' > "$B/pio"; printf '#!/bin/sh\nexit 0\n' > "$B/sleep"
chmod +x "$B"/* "$R/scripts/gate.sh" "$R/tools/make_manifest.py"
fails=0
# name expect-exit pattern diag-json args...   (env: DIRTY, POST "code sent", AFTER = diag after the POST)
run() {
  n=$1 want=$2 pat=$3 d=$4; shift 4
  rm -f "$T/posted" "$T/clock"
  out=$(PATH="$B:$PATH" FAKE_DIR=$T FAKE_DIAG=$d FAKE_DIRTY=${DIRTY-1} FAKE_POST=${POST:-} FAKE_AFTER=${AFTER:-} \
    ENV_NAME=zz_board_a-x sh "$R/scripts/lan-update.sh" "$@" 192.0.2.1 2>&1); got=$?
  if [ $got -eq "$want" ] && printf '%s' "$out" | grep -q -- "$pat"; then echo "ok:   $n"
  else echo "FAIL: $n (exit $got, want $want, /$pat/)"; printf '%s\n' "$out" | sed 's/^/      /'; fails=$((fails+1)); fi
}
A='{"board":"zz_board_a","fw_seq":1,"up":5,"upd_last":"none"}'
B2='{"board":"zz_board_b","fw_seq":1,"up":5,"upd_last":"none"}'
OLD='{"fw_seq":1,"up":5,"upd_last":"none"}'
run "same board passes the check"            1 "working tree is dirty" "$A"
run "other board is refused"                 1 "refused: .*reports board zz_board_b" "$B2"
run "refusal comes before the build"         1 "pass --other-board" "$B2"
run "no board (older firmware) is refused"   1 "has no \"board\"" "$OLD"
run "--other-board lets another board on"    1 "working tree is dirty" "$B2" --other-board
run "--other-board lets older firmware on"   1 "working tree is dirty" "$OLD" --other-board
run "no diag answer"                         1 "no /api/diag answer" ""
run "unknown option is exit 1, not 2"        1 "unknown option" "$A" --bogus
# clean tree from here: build, gate and manifest are fakes, the POST answer decides
DIRTY=
POST="400 100" AFTER='{"board":"zz_board_a","fw_seq":1,"up":9,"upd_last":"seq"}' \
run "4xx is a refusal: exit 2"               2 "after: fw_seq 1 up 9 s upd_last seq" "$A"
POST="200 100" AFTER='{"board":"zz_board_a","fw_seq":100,"up":2,"upd_last":"none"}' \
run "new fw_seq: exit 0"                     0 "installed: fw_seq 100" "$A"
POST="200 100" AFTER='{"board":"zz_board_a","fw_seq":1,"up":2,"upd_last":"hash"}' \
run "old fw_seq after 200: exit 1"           1 "not installed: the old firmware" "$A"
POST="000 100" AFTER= \
run "no answer within 90 s: exit 3"          3 "no /api/diag answer within 90 s. DO NOT UNPLUG" "$A"
POST="200 40" AFTER="$A" \
run "upload cut short: exit 1"               1 "upload cut short" "$A"
# the image (100 B) against what the device takes
POST="200 100" AFTER='{"board":"zz_board_a","fw_seq":100,"up":2,"upd_last":"none"}' \
run "bin_max at or over the image: sent"     0 "takes up to 100 B (its /api/diag bin_max)" '{"board":"zz_board_a","fw_seq":1,"up":5,"upd_last":"none","bin_max":100}'
POST="200 100" \
run "bin_max under the image: refused"       1 "refused: the image is 1 B over" '{"board":"zz_board_a","fw_seq":1,"up":5,"upd_last":"none","bin_max":99}'
printf 'static constexpr uint32_t kBinMax = 1000000;\nstatic constexpr uint32_t kFirstInstallMax = 0x3C;\n' > "$R/boards/zz_board_a/board.h"
POST="200 100" \
run "no bin_max, first-install cap: refused" 1 "ENV_NAME=zz_board_a-first" "$A"
POST="200 100" \
run "  ... and nothing was sent"             1 "Nothing was sent" "$A"
[ ! -f "$T/posted" ] && echo "ok:   no POST after the refusal" || { echo "FAIL: posted after the refusal"; fails=$((fails+1)); }
[ $fails -eq 0 ] && echo "lan_update_selftest: ok"
exit $fails
