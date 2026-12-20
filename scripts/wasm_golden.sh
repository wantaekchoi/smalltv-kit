#!/bin/sh
# Byte golden: native lib/core vs the wasm build, screen files x (2 times x 5 scenarios + a run from an entry: the
# generated backgrounds' faces step on from it), plus parse_error_keeps_last and item_box.
# Fails if studio/renderer.wasm is missing (scripts/build_wasm.sh builds it; `make wasmgolden` does both).
set -eu
cd "$(dirname "$0")/.."
command -v node >/dev/null || { echo "wasm_golden: node not found on PATH" >&2; exit 1; }
TMP="$(mktemp -d "${TMPDIR:-/tmp}/golden.XXXXXX")"; trap 'rm -rf "$TMP"' EXIT
eval "$(python3 tools/features.py sh "$TMP")"   # FEAT_INC, FEAT_SRC: custom_features' portable sources and table
c++ -std=c++17 -O1 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -Ilib/core/src -Istudio $FEAT_INC \
  tools/render_dump.cpp lib/core/src/render.cpp lib/core/src/sun.cpp lib/core/src/asset.cpp lib/core/src/screen_file.cpp lib/core/src/text.cpp \
  lib/core/src/json_pool.cpp lib/core/src/crc32.cpp lib/core/src/settings.cpp $FEAT_SRC -o "$TMP/render_dump"
set -- docs/screens/chuva12.json docs/screens/clock.json test/data/clock12.json test/data/layout_bands.json docs/screens/jelly.json test/data/forecast.json features/fish/face.json \
  features/birds/face.json features/lenia/face.json features/sand/face.json features/fire/face.json features/ridges/face.json features/aurora/face.json
"$TMP/render_dump" "$TMP" "$@"
node tools/wasm_golden.mjs "$TMP" "$@"
