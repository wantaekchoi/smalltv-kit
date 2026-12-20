#!/bin/sh
# The renderer must build for wasm32-freestanding with no libc (the studio runs the same code).
# A libc header or call in these sources fails here (studio/stub/string.h is the one stand-in, as in build_wasm.sh).
set -eu
cd "$(dirname "$0")/.."
TMP="$(mktemp -d "${TMPDIR:-/tmp}/wasm.XXXXXX")"; trap 'rm -rf "$TMP"' EXIT   # zig ignores -o /dev/null and drops a .o in cwd
eval "$(python3 tools/features.py sh "$TMP")"   # FEAT_INC, FEAT_SRC: custom_features' portable sources and table
for f in lib/core/src/render.cpp lib/core/src/sun.cpp lib/core/src/asset.cpp lib/core/src/crc32.cpp lib/core/src/json_pool.cpp lib/core/src/screen_file.cpp lib/core/src/text.cpp lib/core/src/manifest.cpp lib/core/src/upload_session.cpp $FEAT_SRC; do
  zig c++ -target wasm32-freestanding -nostdlib -fno-exceptions -fno-rtti -std=c++17 \
    -Wall -Wextra -Werror -O2 -Ilib/core/src $FEAT_INC -isystem studio/stub -c "$f" -o "$TMP/$(basename "$f").o"
done
echo "wasm_check: OK"
