// Native half of the simulator golden (scripts/sim_golden.sh): the same calls as tools/sim_golden.mjs makes into
// renderer.wasm, through studio/sim_api.cpp built for the host.
// usage: sim_dump OUT.rgb565 OUT.csv screen.json forecast.json near.json
// Script: 2026-11-16 12:00 KST, rotation every minute, the forecast at 0 s and one synthetic aircraft at 0 s
// (12 km east, flying west at 180 kt, no map); 360 s in 1 s calls, long enough for it to leave the map window (~344 s).
// Every 5th second: a frame and "s,state,turns".
#include <stdio.h>
#include <stdint.h>
extern "C" {
char* sim_buf();
int sim_screen(uint32_t n);
int sim_weather(uint32_t n);
int sim_fix(uint32_t n, uint32_t simMs);
void sim_set(int bri, int nightBri, int nightFrom, int nightTo, int rotateMin);
void sim_reset();
int sim_step(uint32_t utc, int32_t tz, uint32_t simMs);
int sim_turns();
const uint16_t* sim_draw(int user);
}

static uint32_t load(const char* path) {
  FILE* f = fopen(path, "rb");
  if (!f) { fprintf(stderr, "cannot open %s\n", path); return 0; }
  uint32_t n = (uint32_t)fread(sim_buf(), 1, 2049, f);
  fclose(f);
  return n;
}

int main(int argc, char** argv) {
  if (argc != 6) { fprintf(stderr, "usage: sim_dump OUT.rgb565 OUT.csv screen.json forecast.json near.json\n"); return 2; }
  const uint32_t utc0 = 1794798000;   // 2026-11-16 03:00 UTC = 12:00 KST
  const int32_t tz = 9 * 3600;
  sim_set(160, 40, 0, 6, 1);
  sim_reset();
  if (sim_screen(load(argv[3])) != 0 || sim_weather(load(argv[4])) != 0) { fprintf(stderr, "screen or forecast refused\n"); return 1; }
  sim_step(utc0, tz, 0);
  if (sim_fix(load(argv[5]), 0) != 1) { fprintf(stderr, "relay answer refused\n"); return 1; }
  FILE* out = fopen(argv[1], "wb");
  FILE* csv = fopen(argv[2], "w");
  if (!out || !csv) return 1;
  for (uint32_t s = 0; s <= 360; s++) {
    int st = sim_step(utc0 + s, tz, s * 1000);
    if (s % 5) continue;
    fwrite(sim_draw(0), 2, 240 * 240, out);
    fprintf(csv, "%u,%d,%d\n", s, st, sim_turns());
  }
  fclose(out); fclose(csv);
  return 0;
}
