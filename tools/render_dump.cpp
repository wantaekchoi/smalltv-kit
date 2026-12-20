// Native half of the wasm golden: render screen files x scenarios 0..4 with the same lib/core, write RGB565 bytes.
// usage: render_dump OUTDIR screen.json...   -> OUTDIR/<path, / as _>.<hhmm>.<scenario>.rgb565 at 09:15 and 13:05, and
// OUTDIR/<basename>.run.rgb565: the face entered at kRunT (scenario 0, 09:15), then kRunN frames kRunStepMs apart (a
// generated background's progression from its entry, gen_kit.h). tools/wasm_golden.mjs does the same.
#include <stdio.h>
#include <string.h>
#include "../studio/frame.h"
#include "screen_file.h"

static uint16_t buf[240 * 240];
static constexpr uint32_t kRunT = 3779000, kRunN = 40, kRunStepMs = 100;

static bool dump(const char* dir, const char* base, const char* tag) {
  char path[512]; snprintf(path, sizeof path, "%s/%s.%s.rgb565", dir, base, tag);
  FILE* out = fopen(path, "wb");
  if (!out) { fprintf(stderr, "cannot write %s\n", path); return false; }
  fwrite(buf, 1, sizeof buf, out);
  fclose(out);
  return true;
}

int main(int argc, char** argv) {
  for (int a = 2; a < argc; a++) {
    static char json[kScreenMax + 1];
    FILE* in = fopen(argv[a], "rb");
    if (!in) { fprintf(stderr, "cannot open %s\n", argv[a]); return 1; }
    uint32_t n = (uint32_t)fread(json, 1, kScreenMax, in);
    fclose(in);
    Screen s;
    if (screenParse(json, n, &s) != ScrErr::Ok) { fprintf(stderr, "parse failed: %s\n", argv[a]); return 1; }
    char base[256];   // the path with '/' as '_': every features/<name>/face.json is face.json
    snprintf(base, sizeof base, "%s", argv[a]);
    for (char* p = base; *p; p++) if (*p == '/') *p = '_';
    static const uint8_t times[2][2] = {{9, 15}, {13, 5}};   // 13:05 shows 1:05 on an h12 clock
    for (int t = 0; t < 10; t++) {
      int sc = t % 5, hh = times[t / 5][0], mm = times[t / 5][1];
      screenRender(s, scenarioFrame(sc, (uint8_t)hh, (uint8_t)mm), {0, 0, 240, 240}, buf);
      char tag[16]; snprintf(tag, sizeof tag, "%02d%02d.%d", hh, mm, sc);
      if (!dump(argv[1], base, tag)) return 1;
    }
    Screen none{};   // leave the face, so the run enters it afresh
    screenRender(none, Frame{}, {0, 0, 1, 1}, buf);
    Frame f = scenarioFrame(0, 9, 15);
    for (uint32_t i = 0; i <= kRunN; i++) {
      f.ms = kRunT + i * kRunStepMs;
      screenRender(s, f, {0, 0, 240, 240}, buf);
    }
    if (!dump(argv[1], base, "run")) return 1;
  }
  return 0;
}
