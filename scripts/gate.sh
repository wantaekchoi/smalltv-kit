#!/bin/sh
# Gates for the firmware. No serial on the device, so the recovery path is locked.
#   gate.sh pre             hash lock + size budget + raw image check, no stale .gz, ELF symbols
#                           (needs a built firmware; for the shipping envs only: a *-rehearsal image
#                           fails the "no library updater" check by design)
#   gate.sh lock            rewrite boot.lock and boards/<board>/boot.lock (changing an existing lock needs an ADR;
#                           a new board's first boards/<board>/boot.lock does not, docs/make/porting.md 3.6)
#   gate.sh judge [--from-file F]
#                           record /api/diag (HOST required, no default); decide "judgeable"
# Env: HOST, SIZE_TOOL, NM_TOOL, BUILD_DIR, LOCK, BOARDLOCK, LEDGER (overrides, used by gate_selftest.sh), IRAM_MAX/DATA_MAX/BIN_MAX/FIRST_MAX (budget overrides, for testing; FIRST_MAX applies to any env), ENV_NAME (required for pre and lock: a platformio.ini env), BOARD (default: ENV_NAME up to the first "-", a directory under boards/), GATE_LOG (default .gate/diag.tsv)
set -u
cd "$(dirname "$0")/.." || exit 2

ENV_NAME="${ENV_NAME:-}"
BUILD="${BUILD_DIR:-.pio/build/$ENV_NAME}"
LOCK="${LOCK:-boot.lock}"
GATE_LOG_SET="${GATE_LOG:-}"
GATE_LOG="${GATE_LOG:-.gate/diag.tsv}"
# Budgets (T0 Ruling 2; BIN_MAX: T1 Ruling 3, two images of this size, each rounded up to 4 KiB, must fit
# below the board's FS start, docs/make/porting.md 3.3;
# DATA_MAX: T2 Ruling 3, DS p13 "Heap + Data around 50 kB" is the real limit, the tile buffer needs it).
IRAM_MAX="${IRAM_MAX:-32768}"
DATA_MAX="${DATA_MAX:-49152}"
# H4 (docs/adr/0001-framework-boundary.md): the board directory is the only copy of BIN_MAX (board.h kBinMax)
# and of the expected _FS_end (its one .ld). The ledger sector is the core's (src/app_main.cpp, locked).
BOARD="${BOARD:-${ENV_NAME%%-*}}"
BOARDDIR="boards/$BOARD"
# board.h lines are read with one regex each, the same ones tools/make_manifest.py uses: a declaration at the
# start of a line (comments and other text do not match), decimal or 0x hex.
NUM='(0x[0-9A-Fa-f]+|[0-9]+)'
board_bin_max() {
  v=$(sed -nE "s/^[[:space:]]*static constexpr uint32_t kBinMax[[:space:]]*=[[:space:]]*$NUM[[:space:]]*;.*/\1/p" "$BOARDDIR/board.h" 2>/dev/null | head -n1)
  [ -n "$v" ] && echo $((v))
}
BIN_MAX="${BIN_MAX:-$(board_bin_max)}"
# Optional board.h kFirstInstallMax: the cap for the first install from the seller firmware (its FS start,
# not ours, bounds the staging area; docs/adr/0006). Empty = the board has none.
FIRST_MAX_H=$(sed -nE "s/^[[:space:]]*static constexpr uint32_t kFirstInstallMax[[:space:]]*=[[:space:]]*$NUM[[:space:]]*;.*/\1/p" "$BOARDDIR/board.h" 2>/dev/null | head -n1)
# It caps only the first-install image, an env named <board>-first; an update image (any other env) goes onto a
# device already on our layout, under kBinMax (lan-update.sh asks the device which one it runs).
case "$ENV_NAME" in *-first) FIRST_ENV=1 ;; *) FIRST_ENV=0 ;; esac
if [ -z "${FIRST_MAX+x}" ]; then   # FIRST_MAX set = override for gate_selftest.sh
  FIRST_MAX=""; [ $FIRST_ENV = 1 ] && FIRST_MAX=${FIRST_MAX_H:+$((FIRST_MAX_H))}
fi
# H2 raw settings sectors, when the board has them: "A B" or empty (files in the FS).
SETTINGS_H=$(sed -nE "s/^[[:space:]]*static constexpr uint32_t kSettingsA[[:space:]]*=[[:space:]]*$NUM[[:space:]]*,[[:space:]]*kSettingsB[[:space:]]*=[[:space:]]*$NUM[[:space:]]*;.*/\1 \2/p" "$BOARDDIR/board.h" 2>/dev/null | head -n1)
SETTINGS="${SETTINGS-$SETTINGS_H}"   # override for gate_selftest.sh
BOARDLOCK="${BOARDLOCK:-$BOARDDIR/boot.lock}"
FS_END=""
LD=$(find "$BOARDDIR" -maxdepth 1 -name '*.ld' 2>/dev/null)
if [ -n "$LD" ] && [ "$(printf '%s\n' "$LD" | wc -l)" -eq 1 ]; then
  FS_END=$(sed -n 's/.*_FS_end *= *0x\([0-9A-Fa-f]*\) *).*/\1/p' "$LD" | head -n1 | tr 'A-F' 'a-f')
fi
LEDGER="${LEDGER:-$(sed -n 's/.*kLedgerSector *= *\(0x[0-9A-Fa-f]*\);.*/\1/p' src/app_main.cpp | head -n1)}"

sha256() {
  if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | awk '{print $1}'
  else shasum -a 256 "$1" | awk '{print $1}'; fi
}

# Recovery-path files: whole-file hashes (main.cpp calls appSetup(); app_main.cpp holds the boot sequence).
# find, not globs: new files, dotfiles and subdirectories under the locked dirs change the table.
lock_files() {
  {
    find src/boot src/hal/esp8266 -type f
    find lib/core/src -type f \( -name 'boot_ledger.*' -o -name 'image_check.*' -o -name flash_port.h \)
    for f in src/main.cpp src/app_main.cpp tools/secrets.py; do [ -f "$f" ] && echo "$f"; done
  } | LC_ALL=C sort
}

# The board's linker script is on the recovery path too (I4). Its hash lives in the board's own directory,
# so adding a board touches nothing outside it.
# An ESP32 board has the seller's partition table (partitions.csv) in its place.
board_lock_files() { find "$BOARDDIR" -type f \( -name '*.ld' -o -name partitions.csv \) | LC_ALL=C sort; }

lock_table() {  # file-list function
  "$1" | while read -r f; do printf '%s  %s\n' "$(sha256 "$f")" "$f"; done
}

# check_lock LOCKFILE LISTFN: 0 when the table matches
check_lock() {
  if [ ! -f "$1" ]; then echo "FAIL: $1 missing (gate.sh lock)"; return 1; fi
  # temp file, not `diff -`: the sandbox denies diff reading stdin
  cur=$(mktemp "${TMPDIR:-/tmp}/gate.XXXXXX") || exit 2
  lock_table "$2" > "$cur"
  if ! diff "$1" "$cur" >/dev/null 2>&1; then
    echo "실패: 복구 경로 해시 불일치 / FAIL: recovery path hash mismatch ($1); changed:"
    diff "$1" "$cur" | grep '^[<>]' | awk '{print "  " $3}' | sort -u
    echo "  intended? run scripts/gate.sh lock and write an ADR."
    rm -f "$cur"; return 1
  fi
  echo "ok: recovery path hashes match $1"
  rm -f "$cur"
}

size_tool() {
  if [ -n "${SIZE_TOOL:-}" ]; then echo "$SIZE_TOOL"; return 0; fi
  core="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}"
  t="$core/packages/toolchain-xtensa/bin/xtensa-lx106-elf-size"
  if [ -x "$t" ]; then echo "$t"; return 0; fi
  t=$(find "$core/packages" -name xtensa-lx106-elf-size -type f 2>/dev/null | head -n1)
  if [ -n "$t" ]; then echo "$t"; return 0; fi
  command -v xtensa-lx106-elf-size
}

# Prints "iram data" from `size -A` output on stdin; exits 1 if a needed section is
# missing or a total is 0 (a size gate must not pass on output it cannot read). IRAM text is
# .iram0.text when the linker names it; the Arduino ESP8266 core 3.1.2 emits .text + .text1.
sum_sections() {
  awk '
    NF==3 && $2 ~ /^[0-9]+$/ { s[$1]=$2+0 }
    END {
      if (!((".data" in s) && (".rodata" in s) && (".bss" in s))) { print "missing .data/.rodata/.bss" > "/dev/stderr"; exit 1 }
      if (".iram0.text" in s) iram = s[".iram0.text"]
      else if ((".text" in s) && (".text1" in s)) iram = s[".text"]+s[".text1"]
      else { print "missing IRAM text sections" > "/dev/stderr"; exit 1 }
      data = s[".data"]+s[".rodata"]+s[".bss"]
      if (iram <= 0 || data <= 0) { print "zero section totals" > "/dev/stderr"; exit 1 }
      printf "%d %d\n", iram, data
    }'
}

nm_tool() {
  if [ -n "${NM_TOOL:-}" ]; then echo "$NM_TOOL"; return 0; fi
  core="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}"
  t="$core/packages/toolchain-xtensa/bin/xtensa-lx106-elf-nm"
  if [ -x "$t" ]; then echo "$t"; return 0; fi
  t=$(find "$core/packages" -name xtensa-lx106-elf-nm -type f 2>/dev/null | head -n1)
  if [ -n "$t" ]; then echo "$t"; return 0; fi
  command -v xtensa-lx106-elf-nm
}

need_env() { [ -n "$ENV_NAME" ] || { echo "ENV_NAME is required (a platformio.ini env, e.g. ENV_NAME=<env> $0 $1)"; exit 2; }; }

cmd_lock() {
  need_env lock
  [ -d "$BOARDDIR" ] || { echo "no board directory $BOARDDIR"; exit 2; }
  lock_table lock_files > "$LOCK" || exit 2
  lock_table board_lock_files > "$BOARDLOCK" || exit 2
  echo "$LOCK ($(wc -l < "$LOCK" | tr -d ' ') files) and $BOARDLOCK ($(wc -l < "$BOARDLOCK" | tr -d ' ')) written. Write an ADR for why the recovery path changed."
}

# ESP32 board (boards/<b>/partitions.csv, docs/adr/0011): the ESP8266 checks (IRAM, _FS_end, ledger, raw settings
# sectors, recovery handler) have no subject there. The build's tools/esp32_image.py already refused rollback,
# atomics, an app-slot writer and a size over kBinMax or the slot; this repeats the size and the locks.
cmd_pre_esp32() {
  fail=0
  check_lock "$LOCK" lock_files || fail=1
  check_lock "$BOARDLOCK" board_lock_files || fail=1
  bin="$BUILD/firmware.bin"
  [ -f "$bin" ] || { echo "FAIL: $bin missing (pio run -e $ENV_NAME)"; exit 1; }
  [ -n "$BIN_MAX" ] || { echo "FAIL: cannot read kBinMax from $BOARDDIR/board.h"; exit 1; }
  binsz=$(wc -c < "$bin" | tr -d ' ')
  echo "sizes: bin=$binsz/$BIN_MAX (ESP32)"
  [ "$binsz" -le "$BIN_MAX" ] || { echo "FAIL: firmware.bin over budget"; fail=1; }
  [ "$(head -c1 "$bin" | od -An -tx1 | tr -d ' \n')" = "e9" ] || { echo "FAIL: firmware.bin first byte is not 0xE9"; fail=1; }
  other=$(find "$BOARDDIR" -mindepth 1 \( -type d -o \( -type f ! -name board.h ! -name '*.cpp' ! -name partitions.csv ! -name boot.lock \) \) -print 2>/dev/null)
  if [ -n "$other" ]; then
    echo "FAIL: $BOARDDIR may hold only board.h, *.cpp, partitions.csv and boot.lock; found:"; printf '  %s\n' $other; fail=1
  fi
  if [ $fail -eq 0 ]; then echo "통과 / pre: PASS"; else echo "pre: FAIL"; fi
  exit $fail
}

cmd_pre() {
  need_env pre
  [ -f "$BOARDDIR/partitions.csv" ] && cmd_pre_esp32
  fail=0
  if [ -z "$BIN_MAX" ] || [ -z "$FS_END" ] || [ -z "$LEDGER" ]; then
    echo "FAIL: cannot read kBinMax from $BOARDDIR/board.h, _FS_end from the .ld in $BOARDDIR (exactly one) or kLedgerSector from src/app_main.cpp"; exit 1
  fi
  # (1) recovery-path hash locks: the core's and the board's
  check_lock "$LOCK" lock_files || fail=1
  check_lock "$BOARDLOCK" board_lock_files || fail=1
  # (2) size budget
  elf="$BUILD/firmware.elf"; bin="$BUILD/firmware.bin"
  if [ ! -f "$elf" ] || [ ! -f "$bin" ]; then
    echo "FAIL: build outputs missing in $BUILD (pio run -e $ENV_NAME)"; exit 1
  fi
  tool=$(size_tool)
  if [ -z "$tool" ]; then echo "FAIL: xtensa-lx106-elf-size not found"; exit 1; fi
  out=$("$tool" -A "$elf") || { echo "FAIL: $tool exited non-zero"; exit 1; }
  sums=$(printf '%s\n' "$out" | sum_sections) || { echo "FAIL: cannot read section sizes from size tool output"; exit 1; }
  set -- $sums
  iram=$1; data=$2
  binsz=$(wc -c < "$bin" | tr -d ' ')
  echo "sizes: iram=$iram/$IRAM_MAX data+rodata+bss=$data/$DATA_MAX bin=$binsz/$BIN_MAX"
  [ "$iram" -le "$IRAM_MAX" ] || { echo "FAIL: IRAM text over budget"; fail=1; }
  [ "$data" -le "$DATA_MAX" ] || { echo "FAIL: data+rodata+bss over budget"; fail=1; }
  [ "$binsz" -le "$BIN_MAX" ] || { echo "FAIL: firmware.bin over budget"; fail=1; }
  if [ -n "$FIRST_MAX" ]; then
    echo "first install: bin=$binsz/$FIRST_MAX (kFirstInstallMax)"
    [ "$binsz" -le "$FIRST_MAX" ] || { echo "FAIL: firmware.bin over kFirstInstallMax: the seller firmware cannot stage it (fewer custom_features in [env:$ENV_NAME], docs/adr/0006)"; fail=1; }
  elif [ $FIRST_ENV = 1 ]; then
    echo "FAIL: $ENV_NAME is a first-install env but $BOARDDIR/board.h has no kFirstInstallMax"; fail=1
  elif [ -n "$FIRST_MAX_H" ]; then
    echo "first install: not this image (update image, kBinMax only; ENV_NAME=$BOARD-first builds it, cap $((FIRST_MAX_H)))"
  fi
  # (3) the upload is the raw image; a .gz here is a stale artifact someone could upload
  [ ! -e "$BUILD/firmware.bin.gz" ] || { echo "FAIL: stale $BUILD/firmware.bin.gz (builds no longer make it; delete it)"; fail=1; }
  [ "$(head -c1 "$bin" | od -An -tx1 | tr -d ' \n')" = "e9" ] || { echo "FAIL: firmware.bin first byte is not 0xE9"; fail=1; }
  # (4) ELF symbols: platformio.ini picks the linker script and the build flags, and is not
  # in boot.lock, so check what was actually built. _FS_end must be the board .ld's, the boot ledger sector
  # must lie outside the FS (I1), raw settings sectors must clear the FS, the ledger and the SDK area, and recovery must be our raw handler, not the library updater (which accepts gzip and has a
  # Filesystem field).
  nmt=$(nm_tool)
  if [ -z "$nmt" ]; then echo "FAIL: xtensa-lx106-elf-nm not found"; exit 1; fi
  syms=$("$nmt" -C "$elf") || { echo "FAIL: $nmt exited non-zero"; exit 1; }
  fs_end=$(printf '%s\n' "$syms" | awk '$NF=="_FS_end" {print $1}')
  if [ -z "$fs_end" ]; then echo "FAIL: cannot read _FS_end from nm output"; exit 1; fi
  echo "symbols: _FS_end=$fs_end"
  [ "$fs_end" = "$FS_END" ] || { echo "FAIL: _FS_end is $fs_end, expected $FS_END from the .ld in $BOARDDIR (ldscript or custom_board in platformio.ini?)"; fail=1; }
  fs_start=$(printf '%s\n' "$syms" | awk '$NF=="_FS_start" {print $1}')
  if [ -z "$fs_start" ]; then echo "FAIL: cannot read _FS_start from nm output"; exit 1; fi
  # flash offset = symbol - 0x40200000 (the flash mapping); the ledger is one 4 KiB sector
  fs0=$((0x$fs_start - 0x40200000)); fs1=$((0x$fs_end - 0x40200000)); led=$((LEDGER))
  printf 'ledger: sector 0x%X, FS 0x%X-0x%X\n' "$led" "$fs0" "$fs1"
  if [ $((led + 0x1000)) -gt "$fs0" ] && [ "$led" -lt "$fs1" ]; then
    echo "FAIL: boot ledger sector is inside the FS (I1; move the FS in the .ld in $BOARDDIR)"; fail=1
  fi
  # The board directory is on the quote include path (-iquote, platformio.ini). Framework headers use quote
  # includes ("Arduino.h" from WiFiClient.h), so any other header here would replace the framework's, also
  # under the locked recovery files. Only board.h, .cpp, the .ld and boot.lock may live here, no subdirectories.
  other=$(find "$BOARDDIR" -mindepth 1 \( -type d -o \( -type f ! -name board.h ! -name '*.cpp' ! -name '*.ld' ! -name boot.lock \) \) -print 2>/dev/null)
  if [ -n "$other" ]; then
    echo "FAIL: $BOARDDIR may hold only board.h, *.cpp, one .ld and boot.lock; found:"; printf '  %s\n' $other; fail=1
  fi
  # H2: a SectorFlash with a literal address in the board's .cpp would dodge the check below.
  if grep -nE 'SectorFlash[^;]*\(0x|SectorFlash[^;]*\([0-9]' "$BOARDDIR"/*.cpp 2>/dev/null; then
    echo "FAIL: SectorFlash with a literal address in $BOARDDIR; use board.h kSettingsA/kSettingsB"; fail=1
  fi
  if grep -q SectorFlash "$BOARDDIR"/*.cpp 2>/dev/null && [ -z "$SETTINGS_H" ]; then
    echo "FAIL: $BOARDDIR uses SectorFlash but board.h has no 'static constexpr uint32_t kSettingsA = .., kSettingsB = ..;'"; fail=1
  fi
  # each raw settings sector: 4 KiB aligned, outside the FS, not the ledger, below 0x3FB000 (EEPROM, RF cal,
  # SDK Wi-Fi), and the two differ
  prev=""
  for a in $SETTINGS; do
    sec=$((a))
    printf 'settings: sector 0x%X\n' "$sec"
    if [ $((sec % 0x1000)) -ne 0 ] || [ "$sec" -eq "$led" ] || [ $((sec + 0x1000)) -gt $((0x3FB000)) ] \
       || { [ $((sec + 0x1000)) -gt "$fs0" ] && [ "$sec" -lt "$fs1" ]; } || [ "$sec" = "$prev" ]; then
      echo "FAIL: settings sector 0x$(printf %X "$sec") overlaps the FS, the ledger, 0x3FB000+ or the other sector, or is not 4 KiB aligned"; fail=1
    fi
    prev=$sec
  done
  printf '%s\n' "$syms" | grep -q 'rawUploadRoutes(' || { echo "FAIL: rawUploadRoutes missing from the ELF"; fail=1; }
  if printf '%s\n' "$syms" | grep -q 'ESP8266HTTPUpdateServer'; then
    echo "FAIL: ESP8266HTTPUpdateServer is linked (accepts gzip; REHEARSAL_UPLOAD build? pre is for a shipping env, not *-rehearsal)"; fail=1
  fi
  if [ $fail -eq 0 ]; then echo "통과 / pre: PASS"; else echo "pre: FAIL"; fi
  exit $fail
}

# Parse one diag JSON into TSV: build reset boots rp dummy. Exit 1 on bad input.
parse_diag() {
  python3 -I -c '
import json, sys
try:
    d = json.load(open(sys.argv[1]))
    row = [str(d[k]) for k in ("build", "reset", "boots", "rp", "dummy")]
except Exception as e:
    sys.stderr.write("judge: bad diag JSON (%s)\n" % type(e).__name__)
    sys.exit(1)
if any("\t" in c or "\n" in c for c in row):
    sys.exit(1)
print("\t".join(row))' "$1"
}

# Reads the log; judgeable when one build has records with different reset, one "Power On".
# Rows with dummy != 0 never count.
verdict() {
  awk -F'\t' '
    $6 != "0" { next }
    { b=$2; r=$3; if (!((b,r) in seen)) { seen[b,r]=1; n[b]++ }
      if (r=="Power On") po[b]=1 }
    END { ok=0
      for (b in n) if (n[b]>=2 && po[b]) { ok=1; print "판정 가능 / judgeable: build [" b "] has Power On plus another reset reason" }
      if (!ok) print "not judgeable yet: need 2 records with different reset (one Power On) from the same build"
      exit ok?0:1 }' "$1"
}

cmd_judge() {
  src=""; log="$GATE_LOG"
  if [ "${1:-}" = "--from-file" ]; then
    src="${2:-}"; [ -f "$src" ] || { echo "judge: --from-file needs a file"; exit 2; }
    # canned data never lands in the real log unless GATE_LOG is set explicitly
    log="${GATE_LOG_SET:-.gate/diag-fromfile.tsv}"
    echo "[from-file: test data, not a device judgment; log $log]"
  fi
  tmp=$(mktemp "${TMPDIR:-/tmp}/gate.XXXXXX"); trap 'rm -f "$tmp"' EXIT
  if [ -n "$src" ]; then cp "$src" "$tmp"
  else
    [ -n "${HOST:-}" ] || { echo "usage: HOST=<device ip> $0 judge   (HOST is required; or use --from-file F)"; exit 2; }
    curl -fsS --max-time 5 "http://$HOST/api/diag" -o "$tmp" || { echo "judge: GET http://$HOST/api/diag failed"; exit 1; }
  fi
  row=$(parse_diag "$tmp") || exit 1
  mkdir -p "$(dirname "$log")"
  printf '%s\t%s\n' "$(date -u +%Y-%m-%dT%H:%M:%SZ)" "$row" >> "$log"
  echo "recorded: $row"
  dummy=$(printf '%s' "$row" | awk -F'\t' '{print $5}')
  if [ "$dummy" != "0" ]; then
    echo "!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!"
    echo "!! WARNING: dummy=$dummy. This image has a PUBLIC recovery password. !!"
    echo "!! Do not judge or deploy it; rebuild with the real secrets.env. !!"
    echo "!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!"
  fi
  verdict "$log"
}

case "${1:-}" in
  pre) cmd_pre ;;
  lock) cmd_lock ;;
  judge) shift; cmd_judge "$@" ;;
  *) echo "usage: $0 pre | lock | judge [--from-file F]"; exit 2 ;;
esac
