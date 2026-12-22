#!/bin/sh
# lib/core + studio/wasm_api.cpp + studio/sim_api.cpp -> studio/renderer.wasm (wasm32-freestanding, no libc;
# studio/stub/string.h stands in for the one libc header flight_poll.cpp and settings.cpp include).
set -eu
cd "$(dirname "$0")/.."
GEN="$(mktemp -d "${TMPDIR:-/tmp}/wasmgen.XXXXXX")"; trap 'rm -rf "$GEN"' EXIT
eval "$(python3 tools/features.py sh "$GEN")"   # FEAT_INC, FEAT_SRC: custom_features' portable sources and table
SIM="sim_buf sim_screen sim_weather sim_fix sim_set sim_theme sim_reset sim_step sim_turns sim_face_label sim_backlight sim_draw sim_render"
ASSET="asset_buf asset_load asset_frame set_companion"   # a feature exports its own (export_name)
zig c++ -target wasm32-freestanding -nostdlib -fno-exceptions -fno-rtti -std=c++17 \
  -O2 -Wall -Wextra -Werror -Ilib/core/src -Istudio $FEAT_INC -isystem studio/stub \
  lib/core/src/render.cpp lib/core/src/sun.cpp lib/core/src/asset.cpp lib/core/src/screen_file.cpp lib/core/src/text.cpp \
  lib/core/src/json_pool.cpp lib/core/src/crc32.cpp studio/wasm_api.cpp \
  \
  lib/core/src/settings.cpp studio/sim_api.cpp $FEAT_SRC \
  -Wl,--no-entry -Wl,--export=in_buf -Wl,--export=parse -Wl,--export=err_name -Wl,--export=set_frame \
  -Wl,--export=render -Wl,--export=item_box -Wl,--export=set_ms -Wl,--export=set_theme $(for f in $SIM $ASSET; do printf ' -Wl,--export=%s' "$f"; done) \
  -Wl,--strip-all -o studio/renderer.wasm
echo "build_wasm: $(wc -c < studio/renderer.wasm | tr -d ' ') bytes"
