#include "fire.h"

namespace {
constexpr int32_t kN = kFireW * kFireH;
struct State { uint8_t heat[kN]; };

const uint16_t kPal[7] PROGMEM = {rgb565(0, 0, 0), rgb565(60, 4, 4), rgb565(150, 20, 8), rgb565(220, 70, 10),
                                  rgb565(250, 150, 30), rgb565(255, 220, 90), rgb565(255, 250, 220)};

void init(State* s, uint32_t, uint32_t) {
  for (int32_t i = 0; i < kN; i++) s->heat[i] = 0;
}

void step(State* s, uint32_t, uint32_t k) {
  uint8_t* h = s->heat;
  int32_t wind = (2 * genSin(k / 5)) / 127;   // -2..2: the cooling map drifts sideways now and then (the flames lean)
  for (int32_t y = 0; y < kFireH - 2; y++)    // top down: rows y + 1 and y + 2 are still last step's
    for (int32_t x = 0; x < kFireW; x++) {
      const uint8_t* s = h + (y + 1) * kFireW;
      int32_t l = x > 0 ? s[x - 1] : s[x], r = x < kFireW - 1 ? s[x + 1] : s[x];
      int32_t v = (l + s[x] + r + s[x + kFireW]) >> 2;   // rises and spreads (Hugo Elias' fire)
      // The cooling map scrolls up with the flames, so cool patches carve the tongues.
      int32_t cool = genNoise2(x * 70 + (int32_t)k * wind * 8, (y + (int32_t)k) * 70, 3) * 7 >> 7;
      v -= cool;
      h[y * kFireW + x] = (uint8_t)(v < 0 ? 0 : v);
    }
  for (int32_t x = 0; x < kFireW; x++) {   // the bed, two rows: flickering embers where slow noise is high
    int32_t n = genNoise2(x * 50, (int32_t)k * 4, 5);
    uint32_t r = genHash(k * 0x9E3779B1U ^ (uint32_t)x);
    uint8_t v = (uint8_t)(n > 70 ? 160 + (r & 95) : (r & 31));
    h[(kFireH - 2) * kFireW + x] = v;
    h[(kFireH - 1) * kFireW + x] = (uint8_t)(160 + ((r >> 8) & 95));
  }
}

void fireDraw(const Item& it, const Frame& f, uint16_t, Rect area, uint16_t* buf) {
  const uint8_t* h = fireHeat(it, f.ms);
  Rect box = {0, 0, kScreenW, kFireH * 4};
  if (!h) { fillRect(area, buf, clipRect(box, area), 0); return; }
  // Each 2 x 2 px quarter of a cell mixes it with its nearest neighbours (9:3:3:1, bilinear at the quarter's centre), so
  // the glow spreads past the 4 px cell edges (The Powder Toy draws its coarse fire light blurred, Renderer.cpp).
  genScaled<2>(box, area, buf, [h](int32_t lx, int32_t ly) {
    int32_t cx = lx >> 1, cy = ly >> 1, nx = cx + ((lx & 1) ? 1 : -1), ny = cy + ((ly & 1) ? 1 : -1);
    if (nx < 0 || nx >= kFireW) nx = cx;
    if (ny < 0 || ny >= kFireH) ny = cy;
    int32_t v = 9 * h[cy * kFireW + cx] + 3 * h[cy * kFireW + nx] + 3 * h[ny * kFireW + cx] + h[ny * kFireW + nx];
    return genRamp(kPal, 7, v >> 4);
  });
}

Rect fireBox(const Item&) { return {0, 0, kScreenW, kFireH * 4}; }
uint8_t fireDirty(const Item& it, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  if (prev.ms / kFireTickMs == cur.ms / kFireTickMs) return 0;
  *out = *span = fireBox(it);
  return 1;
}
}  // namespace

const uint8_t* fireHeat(const Item& it, uint32_t ms) {
  GenHead* h = genSim<State>(it, ms, kFireTickMs, 0xFFFFFFFFU, init, step);   // no epoch: k counts the ticks
  return h ? genBody<State>(h)->heat : nullptr;
}

SMALLTV_COMPONENT(fire) = {"fire", kKeyT, kKeyT, kCompOnce | kCompBoxed | kCompState, (uint16_t)kFireTickMs, fireBox, fireDirty, fireDraw, nullptr};
