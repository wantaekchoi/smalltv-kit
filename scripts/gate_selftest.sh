#!/bin/sh
# Self-test for scripts/gate.sh: fake size tool, canned diag JSON. No device, no build needed.
set -u
cd "$(dirname "$0")/.." || exit 2
G="$PWD/scripts/gate.sh"
T=$(mktemp -d "${TMPDIR:-/tmp}/gate.XXXXXX"); FB=boards/zz_gate_selftest   # a throwaway board, so the test names no real one
trap 'rm -rf "$T" src/boot/selftest_sub "$FB"' EXIT
fails=0
ok()  { echo "ok:   $1"; }
bad() { echo "FAIL: $1"; fails=$((fails+1)); }
expect_fail() { # name cmd...
  n=$1; shift; if "$@" >"$T/out" 2>&1; then bad "$n (expected failure)"; else ok "$n"; fi; }
expect_pass() { n=$1; shift; if "$@" >"$T/out" 2>&1; then ok "$n"; else bad "$n"; sed 's/^/      /' "$T/out"; fi; }

# fake build dir
mkdir "$T/build"
printf '\351xxxx' > "$T/build/firmware.bin"
: > "$T/build/firmware.elf"
# fake board: the Ultra's layout (FS 0x200000-0x3F8000, settings 0x3F8000/0x3F9000)
mkdir -p "$FB"
printf 'namespace board {\nstatic constexpr uint32_t kSettingsA = 0x3F8000, kSettingsB = 0x3F9000;\n// kBinMax = 5;   a comment never counts\nstatic constexpr uint32_t kBinMax = 1000000;\n}\n' > "$FB/board.h"
printf 'SectorFlash board::settingsA(board::kSettingsA), board::settingsB(board::kSettingsB);\n' > "$FB/board.cpp"
printf 'PROVIDE ( _FS_start = 0x40400000 );\nPROVIDE ( _FS_end = 0x405F8000 );\n' > "$FB/eagle.flash.4m2m.zz_gate_selftest.ld"
export ENV_NAME=zz_gate_selftest BUILD_DIR="$T/build" LOCK="$T/boot.lock" BOARDLOCK="$T/board.lock"
sh "$G" lock >/dev/null

cat > "$T/size_good" <<'X'
#!/bin/sh
printf 'x  :\nsection size addr\n.data 100 1\n.rodata 100 2\n.bss 100 3\n.text 10 4\n.text1 20 5\n'
X
cat > "$T/size_empty" <<'X'
#!/bin/sh
exit 0
X
cat > "$T/size_nodata" <<'X'
#!/bin/sh
printf 'section size addr\n.text 10 4\n.text1 20 5\n'
X
cat > "$T/size_noiram" <<'X'
#!/bin/sh
printf 'section size addr\n.data 100 1\n.rodata 100 2\n.bss 100 3\n'
X
cat > "$T/size_zero" <<'X'
#!/bin/sh
printf 'section size addr\n.data 0 1\n.rodata 0 2\n.bss 0 3\n.text 0 4\n.text1 0 5\n'
X
cat > "$T/size_exit" <<'X'
#!/bin/sh
printf 'section size addr\n.data 100 1\n.rodata 100 2\n.bss 100 3\n.text 10 4\n.text1 20 5\n'
exit 3
X
# fake nm: baseline good, each variant changes one thing
cat > "$T/nm_good" <<'X'
#!/bin/sh
printf '405f8000 A _FS_end\n40400000 A _FS_start\n402035fc T rawUploadRoutes(esp8266webserver::ESP8266WebServerTemplate<WiFiServer>&, char const*)\n'
X
cat > "$T/nm_fsend" <<'X'
#!/bin/sh
printf '405fa000 A _FS_end\n40400000 A _FS_start\n402035fc T rawUploadRoutes(esp8266webserver::ESP8266WebServerTemplate<WiFiServer>&, char const*)\n'
X
cat > "$T/nm_lib" <<'X'
#!/bin/sh
printf '405f8000 A _FS_end\n40400000 A _FS_start\n402035fc T rawUploadRoutes(esp8266webserver::ESP8266WebServerTemplate<WiFiServer>&, char const*)\n40210000 W esp8266httpupdateserver::ESP8266HTTPUpdateServerTemplate<WiFiServer>::setup()\n'
X
cat > "$T/nm_noraw" <<'X'
#!/bin/sh
printf '405f8000 A _FS_end\n40400000 A _FS_start\n'
X
cat > "$T/nm_fail" <<'X'
#!/bin/sh
printf '405f8000 A _FS_end\n402035fc T rawUploadRoutes(x)\n'
exit 1
X
cat > "$T/nm_empty" <<'X'
#!/bin/sh
exit 0
X
chmod +x "$T"/size_* "$T"/nm_*
export NM_TOOL="$T/nm_good"

expect_pass "pre passes with readable sizes" env SIZE_TOOL="$T/size_good" sh "$G" pre
grep -q '통과' "$T/out" && ok "pre prints 통과" || bad "pre prints 통과"
for k in empty nodata noiram zero exit; do
  expect_fail "pre fails closed: size tool '$k'" env SIZE_TOOL="$T/size_$k" sh "$G" pre
done
for k in fsend lib noraw fail empty; do
  expect_fail "pre fails: nm '$k'" env SIZE_TOOL="$T/size_good" NM_TOOL="$T/nm_$k" sh "$G" pre
done
expect_fail "pre fails: ledger sector inside the FS" env SIZE_TOOL="$T/size_good" LEDGER=0x3F7000 sh "$G" pre
expect_pass "pre passes: ledger sector right after the FS" env SIZE_TOOL="$T/size_good" LEDGER=0x3F8000 SETTINGS= sh "$G" pre
expect_fail "pre fails: ledger sector on the FS start" env SIZE_TOOL="$T/size_good" LEDGER=0x200000 sh "$G" pre
expect_fail "pre fails: settings sector on the ledger" env SIZE_TOOL="$T/size_good" SETTINGS="0x3FA000 0x3F9000" sh "$G" pre
expect_fail "pre fails: settings sector inside the FS" env SIZE_TOOL="$T/size_good" SETTINGS="0x3F7000 0x3F9000" sh "$G" pre
expect_fail "pre fails: settings sector in the SDK area" env SIZE_TOOL="$T/size_good" SETTINGS="0x3F8000 0x3FB000" sh "$G" pre
expect_fail "pre fails: both settings sectors the same" env SIZE_TOOL="$T/size_good" SETTINGS="0x3F8000 0x3F8000" sh "$G" pre
expect_fail "pre fails: settings sector not aligned" env SIZE_TOOL="$T/size_good" SETTINGS="0x3F8800 0x3F9000" sh "$G" pre
printf 'SectorFlash board::settingsA(0x3FA000), board::settingsB(board::kSettingsB);\n' > "$FB/board.cpp"
expect_fail "pre fails: SectorFlash with a literal address in the board .cpp" env SIZE_TOOL="$T/size_good" sh "$G" pre
printf 'SectorFlash board::settingsA(board::kSettingsA), board::settingsB(board::kSettingsB);\n' > "$FB/board.cpp"
printf '#error\n' > "$FB/Arduino.h"
expect_fail "pre fails: another header in the board directory" env SIZE_TOOL="$T/size_good" sh "$G" pre
rm -f "$FB/Arduino.h"
expect_pass "pre passes again with only board files" env SIZE_TOOL="$T/size_good" sh "$G" pre
expect_fail "pre fails without ENV_NAME" env -u ENV_NAME SIZE_TOOL="$T/size_good" sh "$G" pre
expect_fail "pre fails: unknown board" env SIZE_TOOL="$T/size_good" BOARD=no_such_board sh "$G" pre
expect_fail "pre fails over IRAM budget" env SIZE_TOOL="$T/size_good" IRAM_MAX=29 sh "$G" pre
expect_fail "pre fails over bin budget" env SIZE_TOOL="$T/size_good" BIN_MAX=4 sh "$G" pre
expect_fail "pre fails over the first-install cap" env SIZE_TOOL="$T/size_good" FIRST_MAX=4 sh "$G" pre
expect_pass "pre passes under the first-install cap" env SIZE_TOOL="$T/size_good" FIRST_MAX=5 sh "$G" pre
# board.h kFirstInstallMax caps only the <board>-first env
cp "$FB/board.h" "$T/board.h.keep"
printf 'namespace board {\nstatic constexpr uint32_t kSettingsA = 0x3F8000, kSettingsB = 0x3F9000;\nstatic constexpr uint32_t kBinMax = 1000000;\nstatic constexpr uint32_t kFirstInstallMax = 4;\n}\n' > "$FB/board.h"
expect_pass "pre: an update image is not held to kFirstInstallMax" env SIZE_TOOL="$T/size_good" sh "$G" pre
grep -q "^first install: not this image" "$T/out" && ok "pre says the update image is not the first-install one" || bad "no first-install note for the update image"
expect_fail "pre fails: the -first image over kFirstInstallMax" env SIZE_TOOL="$T/size_good" ENV_NAME=zz_gate_selftest-first sh "$G" pre
grep -q "over kFirstInstallMax" "$T/out" && ok "  ... for the cap" || bad "-first failed for another reason"
cp "$T/board.h.keep" "$FB/board.h"
expect_fail "pre fails: a -first env on a board without kFirstInstallMax" env SIZE_TOOL="$T/size_good" ENV_NAME=zz_gate_selftest-first sh "$G" pre
grep -q "has no kFirstInstallMax" "$T/out" && ok "  ... for the missing cap" || bad "-first without a cap failed for another reason"
printf '\037\213xxxx' > "$T/build/firmware.bin.gz"
expect_fail "pre fails when a stale firmware.bin.gz exists" env SIZE_TOOL="$T/size_good" sh "$G" pre
rm -f "$T/build/firmware.bin.gz"
printf '\037\213xxxx' > "$T/build/firmware.bin"
expect_fail "pre fails when firmware.bin is not raw (0xE9)" env SIZE_TOOL="$T/size_good" sh "$G" pre
printf '\351xxxx' > "$T/build/firmware.bin"

# lock bypass: new file / dotfile / subdirectory under locked dirs
export SIZE_TOOL="$T/size_good"
mkdir -p src/boot/selftest_sub; echo x > src/boot/selftest_sub/.hidden
expect_fail "lock sees dotfile in subdirectory of src/boot" sh "$G" pre
rm -rf src/boot/selftest_sub
expect_pass "lock passes again after removal" sh "$G" pre
unset SIZE_TOOL

# board lock: a changed table fails pre
printf 'x\n' >> "$BOARDLOCK"
expect_fail "board lock sees a changed table" env SIZE_TOOL="$T/size_good" sh "$G" pre
sh "$G" lock >/dev/null
expect_pass "board lock passes again after relock" env SIZE_TOOL="$T/size_good" sh "$G" pre

# judge
export GATE_LOG="$T/diag.tsv"
J() { sh "$G" judge --from-file "$1"; }
mk() { printf '{"build":"%s","boots":%s,"reset":"%s","rp":"ab","dummy":%s}\n' "$2" "$3" "$4" "$5" > "$1"; }
mk "$T/a" B1 1 "Power On" 0; mk "$T/b" B1 2 "External System" 0
mk "$T/d1" B2 1 "Power On" 1; mk "$T/d2" B2 2 "External System" 1; mk "$T/d3" B3 1 "Power On" 2
expect_fail "one record is not judgeable" J "$T/a"
grep -q 'WARNING' "$T/out" && bad "no warning for dummy=0" || ok "no warning for dummy=0"
expect_fail "judge without HOST and without --from-file fails" env -u HOST sh "$G" judge
grep -q "HOST is required" "$T/out" && ok "missing HOST prints usage" || bad "missing HOST prints usage"
expect_pass "two resets incl. Power On is judgeable" J "$T/b"
grep -q '판정 가능' "$T/out" && ok "prints 판정 가능" || bad "prints 판정 가능"
rm -f "$GATE_LOG"
expect_fail "dummy=1 rows alone are not judgeable" J "$T/d1"
grep -q 'WARNING' "$T/out" && ok "dummy=1 warns" || bad "dummy=1 warns"
expect_fail "dummy=1 pair is not judgeable" J "$T/d2"
expect_fail "dummy=2 is not judgeable" J "$T/d3"
grep -q 'WARNING' "$T/out" && ok "dummy=2 warns" || bad "dummy=2 warns"
# --from-file without GATE_LOG must not touch the real log
unset GATE_LOG
before=$(cat .gate/diag.tsv 2>/dev/null | wc -l)
sh "$G" judge --from-file "$T/a" >/dev/null 2>&1
after=$(cat .gate/diag.tsv 2>/dev/null | wc -l)
rm -f .gate/diag-fromfile.tsv
[ "$before" = "$after" ] && ok "--from-file leaves the real log alone" || bad "--from-file wrote the real log"

[ $fails -eq 0 ] && echo "gate_selftest: PASS" || echo "gate_selftest: $fails FAILED"
exit $fails
