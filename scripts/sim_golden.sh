#!/bin/sh
# Simulator byte golden: studio/sim_api.cpp + lib/core natively (tools/sim_dump.cpp) vs renderer.wasm
# (tools/sim_golden.mjs), same script, every frame and state compared. Needs studio/renderer.wasm (scripts/build_wasm.sh).
set -eu
cd "$(dirname "$0")/.."
command -v node >/dev/null || { echo "sim_golden: node not found on PATH" >&2; exit 1; }
TMP="$(mktemp -d "${TMPDIR:-/tmp}/simgolden.XXXXXX")"; trap 'rm -rf "$TMP"' EXIT
eval "$(python3 tools/features.py sh "$TMP")"   # FEAT_INC, FEAT_SRC: custom_features' portable sources and table
c++ -std=c++17 -O1 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -Ilib/core/src -Istudio $FEAT_INC \
  tools/sim_dump.cpp studio/sim_api.cpp lib/core/src/render.cpp lib/core/src/sun.cpp lib/core/src/asset.cpp lib/core/src/screen_file.cpp lib/core/src/text.cpp \
  lib/core/src/json_pool.cpp lib/core/src/crc32.cpp \
  lib/core/src/settings.cpp $FEAT_SRC \
  -o "$TMP/sim_dump"
for screen in docs/screens/clock.json test/data/layout_bands.json; do   # a layout face too (slots, face h12 and c)
  set -- "$screen" test/data/open-meteo-forecast.json studio/sim_near.json
  "$TMP/sim_dump" "$TMP/sim.rgb565" "$TMP/sim.csv" "$@"
  node tools/sim_golden.mjs "$TMP/sim.rgb565" "$TMP/sim.csv" "$@"
done
