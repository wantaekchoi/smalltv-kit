#include "sand.h"

namespace {
constexpr int32_t kN = kSandW * kSandH;
// g: the cells. x0..x1, y0..y1: the cells the last step changed (x0 > x1: none), all of them after an init.
struct State { uint8_t g[kN]; int8_t x0, y0, x1, y1; };
void mark(State* s, int32_t x, int32_t y) {
  if (x < s->x0) s->x0 = (int8_t)x;
  if (x > s->x1) s->x1 = (int8_t)x;
  if (y < s->y0) s->y0 = (int8_t)y;
  if (y > s->y1) s->y1 = (int8_t)y;
}

// By night a dark glass, by day a pale sky (render.h uiThemeLight), the pale grain a shade deeper so it shows on it.
const uint16_t kGrain[2][6] PROGMEM = {{rgb565(236, 196, 120), rgb565(226, 120, 80), rgb565(240, 220, 200),
                                        rgb565(120, 170, 200), rgb565(200, 150, 190), rgb565(150, 190, 110)},
                                       {rgb565(222, 170, 88), rgb565(214, 104, 64), rgb565(176, 150, 124),
                                        rgb565(92, 144, 186), rgb565(184, 124, 176), rgb565(120, 168, 84)}};
const uint16_t kBack[2][2] PROGMEM = {{rgb565(30, 22, 40), rgb565(60, 40, 50)}, {rgb565(214, 232, 244), rgb565(244, 234, 214)}};

void init(State* s, uint32_t, uint32_t) {
  uint8_t* g = s->g;
  for (int32_t i = 0; i < kN; i++) g[i] = 0;
  s->x0 = 0; s->y0 = 0; s->x1 = kSandW - 1; s->y1 = kSandH - 1;
}

// The middle of the shower: it stays 12 cells (its half width) from either wall.
int32_t streamX(uint32_t e, uint32_t k) { return 30 + (14 * genSin(k + e * 90)) / 127 + (4 * genSin(k * 3 + 20)) / 127; }

void step(State* s, uint32_t e, uint32_t k) {
  uint8_t* g = s->g;
  uint32_t seed = genHash(e * 977 + k);
  s->x0 = kSandW; s->y0 = kSandH; s->x1 = -1; s->y1 = -1;
  if (k >= kSandDrain)   // the floor opens
    for (int32_t x = 0; x < kSandW; x++)
      if (g[(kSandH - 1) * kSandW + x]) { g[(kSandH - 1) * kSandW + x] = 0; mark(s, x, kSandH - 1); }
  bool rtl = k & 1;   // sweep direction alternates, so neither side is favoured
  for (int32_t y = kSandH - 2; y >= 0; y--)
    for (int32_t i = 0; i < kSandW; i++) {
      int32_t x = rtl ? kSandW - 1 - i : i;
      uint8_t* c = g + y * kSandW + x;
      if (!*c) continue;
      uint8_t* below = c + kSandW;
      if (!*below) { *below = *c; *c = 0; mark(s, x, y); mark(s, x, y + 1); continue; }
      int32_t d = (genHash(seed + (uint32_t)(y * kSandW + x)) & 1) ? 1 : -1;
      for (int32_t j = 0; j < 2; j++, d = -d) {
        int32_t xx = x + d;
        if (xx < 0 || xx >= kSandW || below[d]) continue;
        below[d] = *c; *c = 0;
        mark(s, x, y); mark(s, xx, y + 1);
        break;
      }
    }
  if (k < kSandDrain - 60) {   // pour: two grains a tick anywhere in a shower 25 cells wide (a thin stream looked like a tap)
    uint8_t hue = (uint8_t)((k / 120 + e) % 6);
    for (uint32_t j = 0; j < 2; j++) {
      uint32_t h = genHash(seed ^ (j + 1) * 0x2545F491U);
      int32_t x = streamX(e, k) + (int32_t)(h % 25) - 12;
      if (x >= 0 && x < kSandW && !g[x]) { g[x] = (uint8_t)(hue << 4 | (1 + (h >> 8) % 15)); mark(s, x, 0); }
    }
  }
}

uint16_t grain(uint8_t v, uint8_t day) { return genMix(pgm_read_word(&kGrain[day][v >> 4]), 0, (v & 15) * 7); }

// A 2 x 2 px quarter of a cell: the grain colour (its own, else the nearest neighbour's) over the background by how
// much of the four nearest cells (9:3:3:1) is sand, so the pile's 4 px steps soften at the edge; inside, grains stay
// grains.
uint16_t pixel(const uint8_t* g, int32_t lx, int32_t ly, uint8_t day) {
  int32_t cx = lx >> 1, cy = ly >> 1, nx = cx + ((lx & 1) ? 1 : -1), ny = cy + ((ly & 1) ? 1 : -1);
  if (nx < 0 || nx >= kSandW) nx = cx;
  if (ny < 0 || ny >= kSandH) ny = cy;
  uint8_t c = g[cy * kSandW + cx], h = g[cy * kSandW + nx], v = g[ny * kSandW + cx], d = g[ny * kSandW + nx];
  uint16_t back = genRamp(kBack[day], 2, cy * 255 / kSandH);
  int32_t a = (c ? 9 : 0) + (h ? 3 : 0) + (v ? 3 : 0) + (d ? 1 : 0);
  if (!a) return back;
  return genMix(back, grain(c ? c : h ? h : v ? v : d, day), a * 16);
}

void sandDraw(const Item& it, const Frame& f, uint16_t, Rect area, uint16_t* buf) {
  const uint8_t* g = sandCells(it, f.ms);
  Rect box = {0, 0, kScreenW, kSandH * 4};
  uint8_t day = uiThemeLight(f);
  if (!g) { fillRect(area, buf, clipRect(box, area), pgm_read_word(&kBack[day][0])); return; }
  genScaled<2>(box, area, buf, [g, day](int32_t lx, int32_t ly) { return pixel(g, lx, ly, day); });
}

Rect sandBox(const Item&) { return {0, 0, kScreenW, kSandH * 4}; }
// The cells this tick's step changed and one cell round them (a quarter blends with its neighbour), not the whole box:
// most of the pile lies still while the stream pours (docs/reference/face-budget.ko.md). No block: the whole box, as drawn.
uint8_t sandDirty(const Item& it, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  if (prev.ms / kSandTickMs == cur.ms / kSandTickMs) return 0;
  GenHead* h = genSim<State>(it, cur.ms, kSandTickMs, kSandEpoch, init, step);
  if (!h) { *out = *span = sandBox(it); return 1; }
  const State* s = genBody<State>(h);
  if (s->x0 > s->x1) return 0;
  int32_t x0 = s->x0 > 0 ? s->x0 - 1 : 0, y0 = s->y0 > 0 ? s->y0 - 1 : 0;
  int32_t x1 = s->x1 < kSandW - 1 ? s->x1 + 1 : kSandW - 1, y1 = s->y1 < kSandH - 1 ? s->y1 + 1 : kSandH - 1;
  *out = *span = {(int16_t)(x0 * 4), (int16_t)(y0 * 4), (int16_t)((x1 - x0 + 1) * 4), (int16_t)((y1 - y0 + 1) * 4)};
  return 1;
}
}  // namespace

const uint8_t* sandCells(const Item& it, uint32_t ms) {
  GenHead* h = genSim<State>(it, ms, kSandTickMs, kSandEpoch, init, step);
  return h ? genBody<State>(h)->g : nullptr;
}

SMALLTV_COMPONENT(sand) = {"sand", kKeyT, kKeyT, kCompOnce | kCompBoxed | kCompState | kCompLightPic, (uint16_t)kSandTickMs, sandBox, sandDirty, sandDraw, nullptr};
