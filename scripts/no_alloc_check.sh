#!/bin/sh
# Static no-allocation check for lib/core/src/*.cpp and the features' portable sources (plan Ruling 1, ADR-0005 F4).
# Compiles each source on its own and fails if the object imports an allocator. A feature's feature.cpp is device
# code (Arduino) and is not built here.
set -u
cd "$(dirname "$0")/.." || exit 2
CXX="${CXX:-c++}"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/noalloc.XXXXXX")" || exit 2; trap 'rm -rf "$TMP"' EXIT
eval "$(python3 tools/features.py sh "$TMP")"   # FEAT_INC, FEAT_SRC: custom_features' portable sources and table
FLAGS="-std=c++17 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -O1 -Ilib/core/src $FEAT_INC"
fail=0; n=0
for f in lib/core/src/*.cpp $FEAT_SRC; do
  [ -e "$f" ] || continue
  n=$((n+1))
  o="$TMP/$(basename "$f").o"
  # shellcheck disable=SC2086
  if ! $CXX $FLAGS -c "$f" -o "$o"; then echo "FAIL compile: $f"; fail=1; continue; fi
  # Mach-O prefixes an extra underscore; ELF does not. Match both.
  bad=$(nm -u "$o" | awk '{print $NF}' | grep -E '^_{0,2}(malloc|calloc|realloc|free)$|^_{1,2}Zn[wa]' || true)
  if [ -n "$bad" ]; then echo "FAIL alloc in $f: $bad"; fail=1; fi
done
[ $fail -eq 0 ] && echo "no_alloc_check: OK ($n source files)"
exit $fail
