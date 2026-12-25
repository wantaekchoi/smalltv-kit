#include "sand.h"

namespace {
constexpr int32_t kN = kSandW * kSandH, kLayers = 3;
constexpr uint32_t kForever = 0xFFFFFFFFU;   // genSim's epoch: the pour keeps its own time, from the entry
// g: the cells. x0..x1, y0..y1: the cells the last step changed (x0 > x1: none), all of them after an init.
// age: ticks since the pour began. seed: the tick it began, so no two pours are alike. pal: its colours.
struct State { uint8_t g[kN]; int8_t x0, y0, x1, y1; uint32_t seed; uint16_t age; uint8_t pal; };
void mark(State* s, int32_t x, int32_t y) {
  if (x < s->x0) s->x0 = (int8_t)x;
  if (x > s->x1) s->x1 = (int8_t)x;
  if (y < s->y0) s->y0 = (int8_t)y;
  if (y > s->y1) s->y1 = (int8_t)y;
}

// [palette][night, day][far, middle, near]: the farther, the closer to the background's colour.
const uint16_t kGrain[kSandPalettes][2][kLayers] PROGMEM = {
    {{rgb565(98, 62, 112), rgb565(196, 88, 84), rgb565(248, 180, 148)}, {rgb565(150, 170, 190), rgb565(226, 140, 110), rgb565(186, 72, 84)}},
    {{rgb565(38, 74, 110), rgb565(46, 140, 156), rgb565(176, 226, 200)}, {rgb565(156, 192, 208), rgb565(74, 156, 172), rgb565(24, 92, 124)}},
    {{rgb565(70, 66, 128), rgb565(150, 96, 176), rgb565(244, 160, 190)}, {rgb565(178, 176, 214), rgb565(166, 120, 190), rgb565(196, 72, 124)}},
    {{rgb565(36, 78, 66), rgb565(84, 140, 92), rgb565(190, 222, 190)}, {rgb565(166, 194, 176), rgb565(96, 150, 110), rgb565(36, 92, 72)}},
    {{rgb565(52, 64, 120), rgb565(110, 120, 180), rgb565(250, 160, 140)}, {rgb565(172, 184, 214), rgb565(236, 140, 124), rgb565(70, 80, 150)}},
    {{rgb565(60, 76, 100), rgb565(120, 150, 178), rgb565(224, 236, 244)}, {rgb565(184, 198, 210), rgb565(120, 146, 170), rgb565(52, 72, 100)}},
    {{rgb565(84, 36, 72), rgb565(168, 52, 92), rgb565(240, 140, 150)}, {rgb565(204, 168, 186), rgb565(206, 96, 124), rgb565(128, 32, 76)}}};   // sunset, sea, violet, forest, dawn, ice, berry
const uint16_t kBack[2][2] PROGMEM = {{rgb565(30, 22, 40), rgb565(60, 40, 50)}, {rgb565(214, 232, 244), rgb565(244, 234, 214)}};

// k: the tick the face came up, or the pour before this one ended.
void init(State* s, uint32_t, uint32_t k) {
  for (int32_t i = 0; i < kN; i++) s->g[i] = 0;
  s->x0 = 0; s->y0 = 0; s->x1 = kSandW - 1; s->y1 = kSandH - 1;
  s->seed = genHash(k); s->age = 0; s->pal = sandPalette(k * kSandTickMs);
}

// The middle of layer l's shower: it stays 12 cells (the half width) from either wall.
int32_t showerX(uint32_t seed, uint32_t age, int32_t l) { return 30 + (14 * genSin(age + seed + l * 85)) / 127 + (4 * genSin(age * 3 + 20)) / 127; }
// A cell holds the three layers, two bits each (0 empty, else a shade): layer 0 is the farthest.
void fall(State* s, int32_t l) {
  uint8_t* g = s->g;
  const int sh = l * 2;
  const uint8_t m = (uint8_t)(3 << sh);
  const uint32_t age = s->age, seed = genHash(s->seed + age * 3 + l);
  if (age >= kSandDrain)   // the floor opens
    for (int32_t x = 0; x < kSandW; x++) {
      uint8_t* c = g + (kSandH - 1) * kSandW + x;
      if (*c & m) { *c &= (uint8_t)~m; mark(s, x, kSandH - 1); }
    }
  bool rtl = age & 1;   // sweep direction alternates, so neither side is favoured
  for (int32_t y = kSandH - 2; y >= 0; y--)
    for (int32_t i = 0; i < kSandW; i++) {
      int32_t x = rtl ? kSandW - 1 - i : i;
      uint8_t* c = g + y * kSandW + x;
      if (!(*c & m)) continue;
      int32_t to = 0;
      uint8_t* below = c + kSandW;
      if (below[0] & m) {
        int32_t d = (genHash(seed + (uint32_t)(y * kSandW + x)) & 1) ? 1 : -1;
        for (int32_t j = 0; j < 2 && !to; j++, d = -d)
          if (x + d >= 0 && x + d < kSandW && !(below[d] & m)) to = d;
        if (!to) continue;
      }
      below[to] |= *c & m; *c &= (uint8_t)~m;
      mark(s, x, y); mark(s, x + to, y + 1);
    }
  if (age < kSandDrain - 60) {   // pour, anywhere in a shower 25 cells wide (a thin stream looked like a tap)
    // Grains a fall. The far pile grows highest, so it shows behind the others.
    const uint32_t n = l == 0 ? 4 : l == 1 ? 2 : age & 1;
    for (uint32_t j = 0; j < n; j++) {
      uint32_t h = genHash(seed ^ (j + 1) * 0x2545F491U);
      int32_t x = showerX(s->seed, age, l) + (int32_t)(h % 25) - 12;
      if (x >= 0 && x < kSandW && !(g[x] & m)) { g[x] |= (uint8_t)((1 + (h >> 8) % 3) << sh); mark(s, x, 0); }
    }
  }
}

void step(State* s, uint32_t e, uint32_t k) {
  if (++s->age >= kSandCycle) { init(s, e, k); return; }
  s->x0 = kSandW; s->y0 = kSandH; s->x1 = -1; s->y1 = -1;
  // The farther, the slower: half speed, two thirds, one cell a tick.
  if (!(s->age & 1)) fall(s, 0);
  if (s->age % 3) fall(s, 1);
  fall(s, 2);
}

// A cell is one flat 4 x 4 px square in the colour of its nearest grain: a blended edge blurred the falling ones.
uint16_t pixel(const uint8_t* g, uint8_t pal, int32_t cx, int32_t cy, uint8_t day) {
  uint8_t c = g[cy * kSandW + cx];
  for (int32_t l = kLayers - 1; l >= 0; l--)
    if (uint8_t v = c >> (l * 2) & 3) return genMix(pgm_read_word(&kGrain[pal][day][l]), 0, (v - 1) * 26);
  return genRamp(kBack[day], 2, cy * 255 / kSandH);
}

void sandDraw(const Item& it, const Frame& f, uint16_t, Rect area, uint16_t* buf) {
  GenHead* h = genSim<State>(it, f.ms, kSandTickMs, kForever, init, step);
  Rect box = {0, 0, kScreenW, kSandH * 4};
  uint8_t day = uiThemeLight(f);
  if (!h) { fillRect(area, buf, clipRect(box, area), pgm_read_word(&kBack[day][0])); return; }
  const State* s = genBody<State>(h);
  genScaled<4>(box, area, buf, [s, day](int32_t cx, int32_t cy) { return pixel(s->g, s->pal, cx, cy, day); });
}

Rect sandBox(const Item&) { return {0, 0, kScreenW, kSandH * 4}; }
// The cells this tick's step changed, not the whole box: most of the pile lies still while it pours
// (docs/reference/face-budget.ko.md). No block: the whole box, as drawn.
uint8_t sandDirty(const Item& it, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  if (prev.ms / kSandTickMs == cur.ms / kSandTickMs) return 0;
  GenHead* h = genSim<State>(it, cur.ms, kSandTickMs, kForever, init, step);
  if (!h) { *out = *span = sandBox(it); return 1; }
  const State* s = genBody<State>(h);
  if (s->x0 > s->x1) return 0;
  *out = *span = {(int16_t)(s->x0 * 4), (int16_t)(s->y0 * 4), (int16_t)((s->x1 - s->x0 + 1) * 4), (int16_t)((s->y1 - s->y0 + 1) * 4)};
  return 1;
}
}  // namespace

// 30 s slots (the shortest face rotation) into a table of 17: no turn of fewer than 17 faces is a multiple of that prime,
// so none shows the same colours each time round. The order repeats a palette at most twice in 17 turns, whatever the turn.
uint8_t sandPalette(uint32_t ms) {
  static const uint8_t kOrder[17] PROGMEM = {0, 5, 1, 4, 6, 2, 3, 2, 4, 3, 1, 5, 1, 0, 0, 6, 2};
  return pgm_read_byte(&kOrder[ms / 30000 % 17]);
}

const uint8_t* sandCells(const Item& it, uint32_t ms) {
  GenHead* h = genSim<State>(it, ms, kSandTickMs, kForever, init, step);
  return h ? genBody<State>(h)->g : nullptr;
}

SMALLTV_COMPONENT(sand) = {"sand", kKeyT, kKeyT, kCompOnce | kCompBoxed | kCompState | kCompLightPic, (uint16_t)kSandTickMs, sandBox, sandDirty, sandDraw, nullptr};
