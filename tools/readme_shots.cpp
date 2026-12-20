// README pictures (tools/readme_shots.py): the simulator (studio/sim_api.cpp, the same lib/core and features as the
// device) on the recorded forecast (test/data/open-meteo-forecast.json) and the made-up aircraft (studio/sim_near.json,
// no map). No device, no place: nothing here knows a position.
// usage: readme_shots OUTDIR forecast.json near.json NAME=screen.json[@MS]...
//   OUTDIR/NAME.rgb565, NAME.light.rgb565: kN frames kStepMs apart from MS after entry (default kWarmMs), dark and light,
//   OUTDIR/flight.rgb565: kN frames of the aircraft passing.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
extern "C" {
char* sim_buf();
int sim_screen(uint32_t n);
int sim_weather(uint32_t n);
int sim_fix(uint32_t n, uint32_t simMs);
void sim_set(int bri, int nightBri, int nightFrom, int nightTo, int rotateMin);
void sim_theme(int t);
void sim_reset();
int sim_step(uint32_t utc, int32_t tz, uint32_t simMs);
const uint16_t* sim_draw(int user);
}

static constexpr uint32_t kUtc0 = 1794798000;   // 2026-11-16 03:00 UTC = 12:00 KST (the forecast's day)
static constexpr int32_t kTz = 9 * 3600;
static constexpr uint32_t kN = 16, kStepMs = 150, kWarmMs = 20000;

static uint32_t load(const char* path) {
  FILE* f = fopen(path, "rb");
  if (!f) { fprintf(stderr, "cannot open %s\n", path); return 0; }
  uint32_t n = (uint32_t)fread(sim_buf(), 1, 2049, f);
  fclose(f);
  return n;
}

static FILE* open(const char* dir, const char* name, const char* ext) {
  char p[512]; snprintf(p, sizeof p, "%s/%s%s", dir, name, ext);
  FILE* f = fopen(p, "wb");
  if (!f) fprintf(stderr, "cannot write %s\n", p);
  return f;
}

int main(int argc, char** argv) {
  if (argc < 4) { fprintf(stderr, "usage: readme_shots OUTDIR forecast.json near.json NAME=screen.json...\n"); return 2; }
  sim_set(160, 40, 0, 6, 0);   // night 00..06, rotation off: the saved screen stays
  for (int a = 4; a < argc; a++) {
    char name[128]; const char* eq = strchr(argv[a], '=');
    if (!eq || eq - argv[a] >= (int)sizeof name) { fprintf(stderr, "bad %s\n", argv[a]); return 2; }
    memcpy(name, argv[a], eq - argv[a]); name[eq - argv[a]] = 0;
    char path[384]; snprintf(path, sizeof path, "%s", eq + 1);
    char* at = strchr(path, '@');
    uint32_t warm = at ? (uint32_t)atol(at + 1) : kWarmMs;
    if (at) *at = 0;
    for (int light = 0; light < 2; light++) {
      sim_theme(light ? 2 : 1);
      sim_reset();
      if (sim_screen(load(path)) != 0 || sim_weather(load(argv[2])) != 0) { fprintf(stderr, "%s refused\n", path); return 1; }
      FILE* out = open(argv[1], name, light ? ".light.rgb565" : ".rgb565");
      if (!out) return 1;
      sim_step(kUtc0, kTz, 0);
      for (uint32_t ms = 0; ms < warm; ms += 100) {   // drawn as on the device, so a background builds up (sand's pile)
        sim_step(kUtc0 + ms / 1000, kTz, ms);
        sim_draw(1);
      }
      for (uint32_t i = 0; i < kN; i++) {
        uint32_t ms = warm + i * kStepMs;
        sim_step(kUtc0 + ms / 1000, kTz, ms);
        fwrite(sim_draw(1), 2, 240 * 240, out);
      }
      fclose(out);
    }
  }
  // The aircraft: 12 km east, west at 180 kt (sim_near.json); Flight from about 100 s, over home near 240 s.
  sim_theme(1);
  sim_reset();
  sim_step(kUtc0, kTz, 0);
  if (sim_fix(load(argv[3]), 0) != 1) { fprintf(stderr, "relay answer refused\n"); return 1; }
  FILE* out = open(argv[1], "flight", ".rgb565");
  if (!out) return 1;
  for (uint32_t s = 0, n = 0; s <= 360 && n < kN; s++) {
    int st = sim_step(kUtc0 + s, kTz, s * 1000);
    if ((st & 3) == 2 && s >= 200 && s % 3 == 0) { fwrite(sim_draw(0), 2, 240 * 240, out); n++; }
  }
  fclose(out);
  return 0;
}
