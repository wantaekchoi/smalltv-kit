#!/bin/sh
# ADR-0001: nothing outside boards/ and platformio.ini knows a board. Fails on, outside boards/:
#   - a board macro (BOARD_...) in code, scripts, tools or tests
#   - a board's name (a directory under boards/) in code, scripts, tools, tests, Makefile or CI
#   - a flash address of the FS or settings area (0x3Fxxxx sectors, 0x403xxxxx-0x405xxxxx) in src/ or lib/
# ADR-0005 F1: the core knows no feature. Fails on, in src/ and lib/core/ (the core; lib/model and lib/transit are the
# transit model and use cases the feature of that name builds on, docs/adr/0010-one-model-clean-architecture.md 2.7):
#   - a feature directory's name (a directory under features/) as a word, code or comment
#   - an #include "features/..." or a FEATURE_... macro
# And: chip #ifs (ESP32/ESP8266) outside src/hal/ past CHIP_IF_MAX.
# Files in boot.lock are skipped: they change only with a relock and an ADR (their stale comments are
# listed in docs/adr/0001-framework-boundary.md).
#   boundary.sh --builds   also ADR-0005 F2: [kit] custom_features minus one feature at a time, each built for
#                          F2_ENV (default: platformio.ini default_envs) in a temporary build dir and gated (gate.sh pre),
#                          lib/core and src unchanged by it (git diff). About 40 s a build.
set -u
cd "$(dirname "$0")/.." || exit 2
T=$(mktemp -d "${TMPDIR:-/tmp}/boundary.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
awk '{print $2 ":"}' boot.lock > "$T/locked"
fail=0
check() {  # label; reads $T/hits
  grep -v -F -f "$T/locked" "$T/hits" > "$T/out"
  [ -s "$T/out" ] || return 0
  echo "boundary: $1"; sed 's/^/  /' "$T/out"; fail=1
}
grep -rnI 'BOARD_' src lib features scripts tools test | grep -v '^scripts/boundary.sh:' > "$T/hits"
check "board macro outside boards/"
for b in $(ls boards); do
  grep -rnIw "$b" src lib features scripts tools test Makefile .github > "$T/hits"
  check "board name $b outside boards/"
done
grep -rnIE '0x3F[0-9A-Fa-f]{4}\b|0x40[3-5][0-9A-Fa-f]{5}\b' src lib > "$T/hits"
check "flash address literal in the core (H2/H4 belong in boards/)"
for f in $(ls features); do
  grep -rnIw "$f" src lib/core > "$T/hits"
  check "feature name $f in the core (F1)"
done
grep -rnIE '#include "features/|(^|[^A-Za-z0-9_])FEATURE_[A-Za-z0-9]' src lib > "$T/hits"
check "feature include or FEATURE_ macro in the core (F1)"
# A chip difference belongs in that chip's adapter, src/hal/<chip>/ (build_src_filter) or src/net/io/<chip>/ (include path),
# kept to the port's contract (lib/core), not in a new #if in shared code. A ceiling: lower it as old ones move out.
CHIP_IF_MAX=22
grep -rnIE 'defined\((ESP32|ESP8266)\)|ifn?def ESP(32|8266)' src lib features | grep -vE '^src/(hal|net/io)/' > "$T/chipif"
if [ "$(wc -l < "$T/chipif")" -gt "$CHIP_IF_MAX" ]; then
  echo "boundary: chip #if outside src/hal/ grew past $CHIP_IF_MAX (move it into the chip's adapter)"; sed 's/^/  /' "$T/chipif"; fail=1
fi
if [ "${1:-}" = "--builds" ]; then
  E="${F2_ENV:-$(sed -n 's/^default_envs *= *\([^ ,]*\).*/\1/p' platformio.ini)}"
  all=$(python3 tools/features.py list) || exit 2
  for f in $all; do
    rest=$(printf '%s\n' $all | grep -vx "$f" | paste -sd, -)
    d="$T/no_$f"
    if ! SMALLTV_FEATURES="$rest" PLATFORMIO_BUILD_DIR="$d" pio run -e "$E" > "$d.log" 2>&1; then
      echo "boundary: F2 build without $f failed"; tail -20 "$d.log" | sed 's/^/  /'; fail=1; continue
    fi
    if ! ENV_NAME="$E" BUILD_DIR="$d/$E" scripts/gate.sh pre > "$d.gate" 2>&1; then
      echo "boundary: F2 gate without $f failed"; sed 's/^/  /' "$d.gate"; fail=1; continue
    fi
    echo "boundary: F2 without $f: $(grep '^sizes:' "$d.gate" | sed 's/^sizes: //')"
  done
  git diff --quiet -- lib/core src || { echo "boundary: F2 builds changed lib/core or src"; fail=1; }
fi
[ $fail -eq 0 ] && echo "boundary: ok"
exit $fail
