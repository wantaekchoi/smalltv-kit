#include "lenia.h"

namespace {
constexpr int32_t kReach = 7, kN = kLeniaW * kLeniaH;   // radius 9, but the weights at |dx| or |dy| 8..9 round to 0
struct State { uint8_t cur, pad[3]; int32_t cam[2]; uint8_t g[2][kN]; };   // 3,372 B of the 3,424 B block

// exp(4 - 1 / (r (1 - r))), r = distance / 9, scaled so the whole disc sums to 4104 (each weight rounded, the sum
// left as it falls so the kernel stays symmetric; made with numpy). One quadrant, [|dy|][|dx|].
const uint8_t kKernel[kReach + 1][kReach + 1] PROGMEM = {
    {0, 0, 7, 25, 40, 40, 25, 7},   {0, 1, 11, 28, 41, 39, 24, 6}, {7, 11, 22, 36, 42, 36, 19, 4},
    {25, 28, 36, 41, 40, 29, 12, 1}, {40, 41, 42, 40, 32, 18, 4, 0}, {40, 39, 36, 29, 18, 6, 0, 0},
    {25, 24, 19, 12, 4, 0, 0, 0},   {7, 6, 4, 1, 0, 0, 0, 0}};
// Growth 2 exp(-d^2 / 2) - 1, Q8, at d = i / 16 standard deviations from mu.
const int16_t kGrowth[65] PROGMEM = {256, 255, 252, 247, 240, 232, 221, 209, 196, 181, 165, 148, 130, 112, 93, 74, 55,
    35, 16, -3, -22, -40, -57, -74, -90, -105, -119, -133, -145, -157, -168, -178, -187, -195, -202, -209, -215, -221,
    -225, -230, -234, -237, -240, -242, -244, -246, -248, -249, -250, -251, -252, -253, -253, -254, -254, -255, -255,
    -255, -255, -255, -256, -256, -256, -256, -256};
constexpr int32_t kMu = 156978, kSigma = 15698;   // Orbium's m 0.15 and s 0.015 of 4104 * 255
// Orbium unicaudatus (Lenia animals.json, R 13, Bert Chan, MIT) shrunk to R 9 (scipy zoom, nearest), cells 0..255.
const uint8_t kOrbium[14][14] PROGMEM = {
    {0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 60, 0, 0, 0},           {0, 0, 0, 0, 35, 53, 21, 18, 26, 18, 65, 0, 0, 0},
    {0, 0, 0, 3, 89, 116, 97, 33, 14, 16, 55, 180, 0, 0},    {0, 0, 9, 33, 87, 103, 72, 34, 0, 0, 12, 102, 0, 0},
    {60, 0, 44, 20, 0, 51, 94, 95, 0, 0, 0, 0, 40, 0},       {0, 31, 28, 0, 0, 69, 129, 137, 0, 0, 0, 0, 132, 0},
    {0, 141, 0, 0, 0, 7, 193, 214, 206, 27, 0, 0, 72, 25},   {0, 0, 0, 0, 0, 0, 223, 245, 248, 143, 0, 0, 57, 36},
    {0, 0, 19, 0, 0, 0, 255, 255, 255, 248, 40, 13, 62, 22}, {0, 0, 114, 0, 0, 0, 217, 255, 220, 221, 85, 50, 59, 10},
    {0, 0, 20, 85, 0, 0, 108, 172, 173, 160, 103, 79, 16, 0}, {0, 0, 0, 42, 38, 30, 86, 127, 139, 127, 86, 62, 0, 0},
    {0, 0, 0, 0, 18, 43, 64, 70, 66, 59, 24, 5, 0, 0},       {0, 0, 0, 0, 0, 0, 26, 33, 30, 20, 0, 0, 0, 0}};
const uint16_t kPal[5] PROGMEM = {rgb565(4, 10, 24), rgb565(10, 60, 90), rgb565(30, 150, 140), rgb565(190, 230, 120),
                                  rgb565(255, 250, 220)};

// One Orbium at a place and in one of 8 headings (flips and a transpose: the kernel is symmetric, so each glides).
void seedOrbium(uint8_t* g, uint32_t seed) {
  for (int32_t i = 0; i < kN; i++) g[i] = 0;
  uint32_t h = genHash(seed);
  int32_t cx = (int32_t)(h % kLeniaW), cy = (int32_t)((h >> 8) % kLeniaH);
  for (int32_t y = 0; y < 14; y++)
    for (int32_t x = 0; x < 14; x++) {
      int32_t u = h & 1 << 16 ? 13 - x : x, v = h & 1 << 17 ? 13 - y : y;
      if (h & 1 << 18) { int32_t t = u; u = v; v = t; }
      g[((cy + y) % kLeniaH) * kLeniaW + (cx + x) % kLeniaW] = pgm_read_byte(&kOrbium[v][u]);
    }
}

// The creature's centre along one axis (n cells, m[i] the mass of row or column i), Q8 cells: the torus circular
// mean, each cell an angle i / n of a turn, the heading of sum m sin, sum m cos found by trying 256 headings.
int32_t centre(const int32_t* m, int32_t n) {
  int64_t sn = 0, cs = 0;
  for (int32_t i = 0; i < n; i++) {
    uint32_t p = (uint32_t)((i * 256 + n / 2) / n);
    sn += (int64_t)m[i] * genSin(p); cs += (int64_t)m[i] * genSin(p + 64);
  }
  int64_t best = INT64_MIN; int32_t q = 0;
  for (int32_t t = 0; t < 256; t++) {
    int64_t d = sn * genSin((uint32_t)t) + cs * genSin((uint32_t)t + 64);
    if (d > best) { best = d; q = t; }
  }
  return q * n;   // q / 256 of a turn of n cells, Q8
}
// The camera follows the centre: snapped on a new creature, else 1/4 of the way each step (the shorter way round).
void follow(State* s, bool snap) {
  const uint8_t* g = s->g[s->cur];
  int32_t col[kLeniaW] = {}, row[kLeniaH] = {};
  for (int32_t y = 0; y < kLeniaH; y++)
    for (int32_t x = 0; x < kLeniaW; x++) { col[x] += g[y * kLeniaW + x]; row[y] += g[y * kLeniaW + x]; }
  int32_t to[2] = {centre(col, kLeniaW), centre(row, kLeniaH)}, n[2] = {kLeniaW * 256, kLeniaH * 256};
  for (int32_t i = 0; i < 2; i++) {
    int32_t d = ((to[i] - s->cam[i]) % n[i] + n[i] + n[i] / 2) % n[i] - n[i] / 2;
    s->cam[i] = ((snap ? to[i] : s->cam[i] + d / 4) + n[i]) % n[i];
  }
}

void init(State* s, uint32_t e, uint32_t) {
  s->cur = 0;
  seedOrbium(s->g[0], e * 101 + 7);
  follow(s, true);
}

void step(State* s, uint32_t e, uint32_t k) {
  const uint8_t* a = s->g[s->cur];
  uint8_t* b = s->g[s->cur ^ 1];
  // Exact shortcuts (the creature covers a few hundred of the 1,680 cells): a cell with no live cell within reach in
  // its rows, or in its columns, sums 0 and is 0, so stays 0; a dead row adds nothing. Weights, each kernel row's
  // reach and a wrapped column index on the stack (244 B): flash reads and the torus wrap cost more than the taps.
  uint8_t kw[kReach + 1][kReach + 1], span[kReach + 1], wrap[kLeniaW + 2 * kReach];
  bool rowLive[kLeniaH] = {}, colLive[kLeniaW] = {}, colNear[kLeniaW] = {};
  for (int32_t i = 0; i <= kReach; i++) {
    span[i] = 0;
    for (int32_t j = 0; j <= kReach; j++)
      if ((kw[i][j] = pgm_read_byte(&kKernel[i][j]))) span[i] = (uint8_t)j;
  }
  for (int32_t i = 0; i < kLeniaW + 2 * kReach; i++) wrap[i] = (uint8_t)((i - kReach + kLeniaW) % kLeniaW);
  for (int32_t y = 0; y < kLeniaH; y++)
    for (int32_t x = 0; x < kLeniaW; x++)
      if (a[y * kLeniaW + x]) rowLive[y] = colLive[x] = true;
  for (int32_t x = 0; x < kLeniaW; x++)
    for (int32_t d = 0; d < 2 * kReach + 1; d++) colNear[x] |= colLive[wrap[x + d]];
  int32_t mass = 0;
  for (int32_t y = 0; y < kLeniaH; y++) {
    bool near = false;
    for (int32_t d = -kReach; d <= kReach; d++) near |= rowLive[(y + d + kLeniaH) % kLeniaH];
    for (int32_t x = 0; x < kLeniaW; x++) {
      int32_t sum = 0;
      if (near && colNear[x]) {
        const uint8_t* wx = wrap + x + kReach;   // wx[dx] = (x + dx) mod kLeniaW
        for (int32_t dy = -kReach; dy <= kReach; dy++) {
          int32_t yy = (y + dy + kLeniaH) % kLeniaH, ay = dy < 0 ? -dy : dy, m = span[ay];
          if (!rowLive[yy]) continue;
          const uint8_t* row = a + yy * kLeniaW;
          const uint8_t* kr = kw[ay];
          for (int32_t dx = -m; dx <= m; dx++) sum += kr[dx < 0 ? -dx : dx] * row[wx[dx]];
        }
      }
      int32_t d = (sum - kMu) * 256 / kSigma;
      d = d < 0 ? -d : d;
      int32_t g = d >= 64 * 16 ? -256 : (int16_t)pgm_read_word(kGrowth + (d >> 4));
      int32_t v = a[y * kLeniaW + x] + (g * 255 + (g >= 0 ? 1280 : -1280)) / 2560;   // dt 0.1
      v = v < 0 ? 0 : (v > 255 ? 255 : v);
      b[y * kLeniaW + x] = (uint8_t)v;
      mass += v;
    }
  }
  s->cur ^= 1;
  bool dead = mass < 20 * 255;
  if (dead) seedOrbium(s->g[s->cur], e * 101 + k * 13 + 7);   // died out: a new one
  follow(s, dead);
}

uint16_t pixel(const uint8_t* g, const int32_t* cam, int32_t lx, int32_t ly) {
  // Logical px (2 x 2 screen px) to cell space, Q8 from the cell centres, the camera's cell at (kScreenW / 2,
  // kLeniaEyeY); bilinear, wrapping like the torus.
  int32_t fx = (2 * lx + 1 - kScreenW / 2) * kLeniaW * 256 / kScreenW + cam[0];
  int32_t fy = (2 * ly + 1 - kLeniaEyeY) * kLeniaH * 256 / kLeniaBoxH + cam[1];
  fx = (fx % (kLeniaW * 256) + kLeniaW * 256) % (kLeniaW * 256);
  fy = (fy % (kLeniaH * 256) + kLeniaH * 256) % (kLeniaH * 256);
  int32_t x0 = fx >> 8, y0 = fy >> 8, tx = fx & 255, ty = fy & 255;
  int32_t x1 = (x0 + 1) % kLeniaW, y1 = (y0 + 1) % kLeniaH;
  x0 %= kLeniaW; y0 %= kLeniaH;
  int32_t top = g[y0 * kLeniaW + x0] * (256 - tx) + g[y0 * kLeniaW + x1] * tx;
  int32_t bot = g[y1 * kLeniaW + x0] * (256 - tx) + g[y1 * kLeniaW + x1] * tx;
  return genRamp(kPal, 5, (top * (256 - ty) + bot * ty) >> 16);
}

void leniaDraw(const Item& it, const Frame& f, uint16_t, Rect area, uint16_t* buf) {
  int32_t cam[2];
  const uint8_t* g = leniaCells(it, f.ms, cam);
  if (!g) { fillRect(area, buf, clipRect(genBox(), area), pgm_read_word(&kPal[0])); return; }
  genScaled<2>({0, 0, kScreenW, kLeniaBoxH}, area, buf, [g, &cam](int32_t lx, int32_t ly) { return pixel(g, cam, lx, ly); });
}

Rect leniaBox(const Item&) { return {0, 0, kScreenW, kLeniaBoxH}; }
uint8_t leniaDirty(const Item& it, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  if (prev.ms / kLeniaTickMs == cur.ms / kLeniaTickMs) return 0;
  *out = *span = leniaBox(it);
  return 1;
}
}  // namespace

const uint8_t* leniaCells(const Item& it, uint32_t ms, int32_t* cam) {
  GenHead* h = genSim<State>(it, ms, kLeniaTickMs, kLeniaEpoch, init, step);
  if (!h) return nullptr;
  State* s = genBody<State>(h);
  if (cam) { cam[0] = s->cam[0]; cam[1] = s->cam[1]; }
  return s->g[s->cur];
}

SMALLTV_COMPONENT(lenia) = {"lenia", kKeyT, kKeyT, kCompOnce | kCompBoxed | kCompState, (uint16_t)kLeniaTickMs, leniaBox, leniaDirty, leniaDraw, nullptr};
