// Replays relay polls through flight_plan + flight_render (the device's code) and dumps the frames.
// usage: flight_replay POLLS area.pack SCREEN.json STEP_MS OUT.rgb565 OUT.csv
// area.pack: the device file (studio/area.py), checked like the device does; its head gives the approach line, its
// wide map the takeover's map (the window round the origin, as features/transit/feature.cpp draws it).
// POLLS (text): "O offE offN" once (rounded query point minus home, m), then per poll "P t_ms n" and n rows
// "A call dHm bDeg altFt gsKt trk" (a relay row; id = flightCallId(call); call "-" = none, alt -1 = none). Times are Unix ms.
// Writes one 240x240 RGB565 frame per STEP_MS from the first poll to the last: Clock/Preview show SCREEN.json
// (KST time of the frame, + the badge in Preview), Flight shows the map and its bands. OUT.csv: t_ms,mode,id,e,n per frame.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../studio/frame.h"
#include "flight_render.h"
#include "pack.h"
#include "screen_file.h"

static uint16_t g_buf[240 * 240];
static uint8_t g_file[kPackMaxB];
struct Poll { uint64_t t; uint8_t n; FlightFix ac[16]; };
static Poll g_polls[4096];


int main(int argc, char** argv) {
  if (argc != 7) { fprintf(stderr, "usage: flight_replay POLLS area.pack SCREEN.json STEP_MS OUT.rgb565 OUT.csv\n"); return 2; }
  FILE* f = fopen(argv[2], "rb");
  if (!f) return 1;
  uint32_t got = (uint32_t)fread(g_file, 1, sizeof g_file, f);
  fclose(f);
  PackCheck chk;
  chk.add(g_file, got);
  PackHead head;
  const char* why = chk.end(&head);
  if (strcmp(why, "ok")) { fprintf(stderr, "pack: %s\n", why); return 1; }
  const int16_t x0 = (kMapW - kFlightW) / 2, y0 = (kMapH - kFlightH) / 2;
  const uint16_t stride = kMapW / 4;
  const uint8_t* g_map = g_file + kPackHeadB + kPackMapB + (uint32_t)y0 * stride;
  static char json[kScreenMax + 1];
  f = fopen(argv[3], "rb");
  if (!f) return 1;
  uint32_t jn = (uint32_t)fread(json, 1, kScreenMax, f);
  fclose(f);
  Screen scr;
  if (screenParse(json, jn, &scr) != ScrErr::Ok) { fprintf(stderr, "screen\n"); return 1; }
  f = fopen(argv[1], "r");
  if (!f) return 1;
  int32_t offE = 0, offN = 0;
  int np = 0;
  char tag[4];
  while (fscanf(f, "%3s", tag) == 1) {
    if (!strcmp(tag, "O")) { if (fscanf(f, "%d %d", &offE, &offN) != 2) return 1; }
    else if (!strcmp(tag, "P")) {
      Poll& p = g_polls[np++];
      unsigned long long t; unsigned n;
      if (fscanf(f, "%llu %u", &t, &n) != 2) return 1;
      p.t = t; p.n = 0;
      for (unsigned i = 0; i < n; i++) {
        char call[16]; unsigned d; int b, alt, gs, trk;
        if (fscanf(f, "%3s %15s %u %d %d %d %d", tag, call, &d, &b, &alt, &gs, &trk) != 7) return 1;
        if (p.n >= 16) continue;
        FlightFix& a = p.ac[p.n++];
        a = {};
        if (strcmp(call, "-")) { strncpy(a.call, call, 8); a.id = flightCallId(a.call); }
        flightPolar((uint16_t)d, (int16_t)b, offE, offN, &a.e, &a.n);
        a.altFt = alt; a.gsKt = (uint16_t)gs; a.trk = (int16_t)trk;
      }
    }
  }
  fclose(f);
  if (!np) return 1;
  uint32_t step = (uint32_t)atoi(argv[4]);
  FILE* out = fopen(argv[5], "wb");
  FILE* csv = fopen(argv[6], "w");
  if (!out || !csv) return 1;
  FlightPath path = head.flags & 1 ? FlightPath{head.pathE, head.pathN, head.hdg, false} : FlightPath{0, 0, 0, true};
  FlightPlan plan;
  uint64_t t0 = g_polls[0].t;
  int next = 0;
  for (uint64_t t = t0; t <= g_polls[np - 1].t + 60000; t += step) {
    uint32_t ms = (uint32_t)(t - t0);   // millis() since the first poll
    while (next < np && g_polls[next].t <= t) { plan.onFix(g_polls[next].ac, g_polls[next].n, (uint32_t)(g_polls[next].t - t0), path); next++; }
    plan.step(ms, false);
    Rect all = {0, 0, 240, 240};
    if (plan.mode == FlightMode::Flight) { flightRender(plan, ms, g_map, all, g_buf, stride, x0); flightBands(plan, all, g_buf); }
    else {
      uint64_t kst = t / 1000 + 9 * 3600;
      screenRender(scr, scenarioFrame(1, (uint8_t)(kst / 3600 % 24), (uint8_t)(kst / 60 % 60)), all, g_buf);
      if (plan.mode == FlightMode::Preview) flightBadge(plan, all, g_buf);
    }
    fwrite(g_buf, 1, sizeof g_buf, out);
    int32_t e = 0, n = 0;
    if (plan.has) plan.pos(ms, &e, &n);
    fprintf(csv, "%llu,%d,%u,%d,%d\n", (unsigned long long)t, (int)plan.mode, plan.has ? plan.t.id : 0u, e, n);
  }
  fclose(out); fclose(csv);
  return 0;
}
