#include "aurora.h"

namespace {
// The field: two octaves of tileable value noise (lattice periods 8 and 16 over 32), built by the compiler.
constexpr uint32_t ch(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
  return x;
}
constexpr int32_t lattice(int32_t i, int32_t j, int32_t period, uint32_t seed) {
  return (int32_t)(ch((uint32_t)((i % period) * 131 + (j % period)) * 0x9E3779B1U + seed) & 255);
}
constexpr int32_t smooth(int32_t f) { return (f * f * (768 - 2 * f)) >> 16; }
constexpr int32_t octave(int32_t x, int32_t y, int32_t cell, uint32_t seed) {
  int32_t period = kAuroraN / cell, i = x / cell, j = y / cell;
  int32_t fx = smooth((x % cell) * 256 / cell), fy = smooth((y % cell) * 256 / cell);
  int32_t a = lattice(i, j, period, seed), b = lattice(i + 1, j, period, seed);
  int32_t c = lattice(i, j + 1, period, seed), d = lattice(i + 1, j + 1, period, seed);
  int32_t top = a + (((b - a) * fx) >> 8), bot = c + (((d - c) * fx) >> 8);
  return top + (((bot - top) * fy) >> 8);
}
constexpr AuroraField makeField() {
  AuroraField f{};
  for (int32_t y = 0; y < kAuroraN; y++)
    for (int32_t x = 0; x < kAuroraN; x++) f.v[y * kAuroraN + x] = (uint8_t)((octave(x, y, 4, 1) * 2 + octave(x, y, 2, 2)) / 3);
  return f;
}

// Colour by height, as the real thing (oxygen 557.7 nm green low, 630 nm red high, a thin pink nitrogen fringe at
// the lower edge): stop 0 is the fringe, then green over the first ~25 px, through a dim mix to red at the top.
const uint16_t kPal[7] PROGMEM = {rgb565(230, 90, 170), rgb565(110, 255, 150), rgb565(50, 230, 110), rgb565(40, 170, 90),
                                  rgb565(120, 100, 80), rgb565(200, 40, 70), rgb565(150, 20, 90)};
constexpr uint16_t kSkyTop = rgb565(2, 4, 14), kSkyLow = rgb565(10, 20, 44), kStar = rgb565(220, 230, 255),
                   kSnow = rgb565(150, 170, 200), kSnowDim = rgb565(80, 95, 125), kRock = rgb565(18, 24, 40),
                   kRockLit = rgb565(40, 50, 72);
constexpr int32_t kRidgeW = kScreenW / 2, kSnowLine = 104;   // logical columns; rows above kSnowLine are snow

int32_t at(int32_t x, int32_t y) { return pgm_read_byte(&kAuroraField.v[(y & (kAuroraN - 1)) * kAuroraN + (x & (kAuroraN - 1))]); }
// The field at (x, y) in Q8 field cells, bilinear, wrapping.
int32_t field(int32_t x, int32_t y) {
  int32_t i = x >> 8, j = y >> 8, fx = x & 255, fy = y & 255;
  int32_t top = at(i, j) * (256 - fx) + at(i + 1, j) * fx, bot = at(i, j + 1) * (256 - fx) + at(i + 1, j + 1) * fx;
  return (top * (256 - fy) + bot * fy) >> 16;
}

uint16_t pixel(int32_t lx, int32_t ly, uint32_t t, const int16_t* ridge) {
  if (ly >= ridge[lx]) {   // lit from the left: slopes rising to the right are bright (mapgen4 shades by slope)
    bool lit = ridge[lx < kRidgeW - 1 ? lx + 1 : lx] < ridge[lx > 0 ? lx - 1 : lx];
    if (ly < kSnowLine + (genNoise1(lx * 60, 6) * 4) / 255) return lit ? kSnow : kSnowDim;
    return lit ? kRockLit : kRock;
  }
  uint16_t c = genMix(kSkyTop, kSkyLow, ly * 256 / 100);
  uint32_t h = genHash2(lx, ly, 3);
  if ((h & 63) == 0 && ((h >> 8) + t / 2) % 19) c = genMix(c, kStar, 96 + (int32_t)((h >> 16) & 127));
  // Curtains: the lower edge waves (the field along one row), rays run up (the field stretched tall).
  int32_t edge = 70 + (field(lx * 85 + (int32_t)t * 86, 5 << 8) - 128) * 24 / 128;
  int32_t up = edge - ly;   // px above the lower edge
  if (up < -2 || up > 60) return c;
  int32_t ray = field(lx * 128 + (int32_t)t * 128, ly * 21 + (11 << 8)) + field(lx * 256 - (int32_t)t * 170, ly * 13 + (21 << 8)) - 200;
  if (ray <= 0) return c;
  int32_t fade = up < 0 ? 128 + up * 60 : 256 - up * 4;   // bright at the edge, gone 60 px up
  int32_t a = ray * fade / 160;
  if (a > 230) a = 230;
  int32_t hue = (up < 0 ? 0 : 36 + ((up * 15) >> 2)) + (field(lx * 64, ly * 32) - 128) / 8;   // height, a little field
  return genMix(c, genRamp(kPal, 7, hue), a);
}

void auroraDraw(const Item&, const Frame& f, uint16_t, Rect area, uint16_t* buf) {
  uint32_t t = f.ms / kAuroraTickMs;
  int16_t ridge[kRidgeW];
  genPeaks(ridge, kRidgeW, 4, 112, 6, 24);
  genScaled<2>(genBox(), area, buf, [t, &ridge](int32_t lx, int32_t ly) { return pixel(lx, ly, t, ridge); });
}

Rect auroraBox(const Item&) { return genBox(); }
uint8_t auroraDirty(const Item& it, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  if (prev.ms / kAuroraTickMs == cur.ms / kAuroraTickMs) return 0;
  *out = *span = auroraBox(it);
  return 1;
}
}  // namespace

const AuroraField kAuroraField PROGMEM = makeField();

SMALLTV_COMPONENT(aurora) = {"aurora", kKeyT, kKeyT, kCompOnce | kCompBoxed, (uint16_t)kAuroraTickMs, auroraBox, auroraDirty, auroraDraw, nullptr};
