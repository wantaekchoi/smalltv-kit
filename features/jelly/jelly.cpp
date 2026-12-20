#include "jelly.h"
#include "sprite_jelly.h"

namespace {
const uint8_t kBayer[16] PROGMEM = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
int8_t sin8(uint8_t i) { return (int8_t)pgm_read_byte(kJellySin + i); }
uint8_t bayer(int32_t x, int32_t y) { return pgm_read_byte(kBayer + (y & 3) * 4 + (x & 3)); }

// Per channel a + b, each channel capped (additive light).
uint16_t add565(uint16_t a, uint16_t b) {
  uint16_t r = (uint16_t)((a >> 11) + (b >> 11)), g = (uint16_t)(((a >> 5) & 63) + ((b >> 5) & 63)), bl = (uint16_t)((a & 31) + (b & 31));
  return (uint16_t)((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (bl > 31 ? 31 : bl));
}

// What one jelly frame needs, read out of flash once per call.
struct JellyNow {
  JellyPlace pl;
  int16_t lx0, ly0, lx1, ly1;   // logical box the canvas can reach (inclusive)
  int32_t y0, amp;               // tentacle root row, sway scale (Q8)
  int32_t x0[9]; uint16_t invL[9]; uint8_t ph[9];
};

void jellyNow(uint32_t tick, JellyNow* n) {
  n->pl = jellyPlace(tick);
  uint8_t f = n->pl.frame;
  n->y0 = (int16_t)pgm_read_word(kJellyRim + f);
  n->amp = pgm_read_word(kJellyAmp + f);
  for (uint8_t k = 0; k < 9; k++) {
    n->x0[k] = pgm_read_word(kJellyTen + (f * 9 + k) * 2);
    n->invL[k] = pgm_read_word(kJellyTen + (f * 9 + k) * 2 + 1);
    n->ph[k] = (uint8_t)(f * 256 / kJellyFrames - 18 * k);   // 0.07 turn later per tentacle
  }
  // Canvas corners on screen: x = px + c*u' - s*v', y = py + s*u' + c*v' (u', v' from the pivot).
  int32_t lo[2] = {32767, 32767}, hi[2] = {-32768, -32768};
  for (uint8_t q = 0; q < 4; q++) {
    int32_t u = ((q & 1) ? kJellyCanvasW : 0) - kJellyPivotX, v = ((q & 2) ? kJellyCanvasH : 0) - kJellyPivotY;
    int32_t xy[2] = {n->pl.x + ((n->pl.c * u - n->pl.s * v) >> 8), n->pl.y + ((n->pl.s * u + n->pl.c * v) >> 8)};   // Q4
    for (uint8_t a = 0; a < 2; a++) { if (xy[a] < lo[a]) lo[a] = xy[a]; if (xy[a] > hi[a]) hi[a] = xy[a]; }
  }
  n->lx0 = (int16_t)((lo[0] >> 4) - 1); n->ly0 = (int16_t)((lo[1] >> 4) - 1);
  n->lx1 = (int16_t)((hi[0] >> 4) + 1); n->ly1 = (int16_t)((hi[1] >> 4) + 1);
}

// Tentacle brightness 0..255 at canvas (u, v) Q8: the brightest of the 9 threads, fading 1 px either side.
int32_t tentacles(const JellyNow& n, int32_t u, int32_t v) {
  int32_t dv = v - n.y0, best = 0;
  if (dv < 0) return 0;
  for (uint8_t k = 0; k < 9; k++) {
    if (u - n.x0[k] > 8 * 256 || n.x0[k] - u > 8 * 256) continue;   // sway + drift stay within 8 px
    int32_t s = (dv * n.invL[k]) >> 16;                              // 0..255 root to tip
    if (s > 255) continue;
    uint8_t ph = (uint8_t)(n.ph[k] - ((s * 115) >> 8));               // the wave runs down the thread
    int32_t a = (n.amp * (307 + ((s * 1152) >> 8))) >> 8;             // sway 1.2 px at the root, 5.7 at the tip
    int32_t x = n.x0[k] + (((k - 4) * 64 * s) >> 8) + ((a * sin8(ph)) >> 7);
    int32_t d = u > x ? u - x : x - u;
    if (d >= 256) continue;
    int32_t b = (pgm_read_byte(kJellyTenVal + n.pl.frame * 64 + (s >> 2)) * (256 - d)) >> 8;
    if (b > best) best = b;
  }
  return best;
}

// Brightness 0..255 -> teal index 1..5 (0 = none), ordered dither at canvas pixel (x, y); as gen_jelly.py ramp_index.
uint8_t tealIndex(int32_t v, int32_t x, int32_t y) {
  int32_t b = bayer(x, y) - 8;
  int32_t lv = ((v * 80) >> 8) + (v < 64 ? b : b / 2);   // level in 1/16
  int32_t i = (lv + 8) >> 4;
  return i <= 0 ? 0 : (uint8_t)(i > 5 ? 5 : i);
}

uint16_t jellyPixel(const JellyNow& n, int16_t lx, int16_t ly) {
  int32_t bi = ((ly * 32) / 115 + bayer(lx, ly) - 4) >> 4;
  uint16_t c = pgm_read_word(kJellyBg + (bi < 0 ? 0 : (bi > 2 ? 2 : bi)));
  if (lx < n.lx0 || lx > n.lx1 || ly < n.ly0 || ly > n.ly1) return c;
  int32_t u, v;
  jellyUV(n.pl, lx, ly, &u, &v);
  if (u < 0 || v < 0 || u >= kJellyCanvasW * 256 || v >= kJellyCanvasH * 256) return c;
  int32_t iu = u >> 8, iv = v >> 8, sx = iu - kJellySheetX, sy = iv - kJellySheetY;
  if (sx >= 0 && sy >= 0 && sx < kJellySheetW && sy < kJellySheetH) {
    uint8_t b = pgm_read_byte(kJellyBits + ((uint32_t)n.pl.frame * kJellySheetH + sy) * (kJellySheetW / 2) + sx / 2);
    uint8_t g = (sx & 1) ? b & 15 : b >> 4;
    if (g) c = add565(c, pgm_read_word(kJellyGlow + g));
  }
  uint8_t t = tealIndex(tentacles(n, u, v), iu, iv);
  if (t) c = add565(c, pgm_read_word(kJellyGlow + t));
  return c;
}

// Background, jelly and plankton over the jelly box, computed once per logical pixel and doubled.
void drawJelly(const Frame& f, Rect area, uint16_t* buf) {
  Rect r = clipRect({0, 0, kScreenW, kJellyBoxH}, area);
  if (r.w <= 0) return;
  JellyNow n;
  jellyNow(f.ms / kJellyTickMs, &n);
  for (int32_t y = r.y; y < r.y + r.h; y++) {
    uint16_t* row = &buf[(y - area.y) * area.w - area.x];
    if ((y & 1) && y > r.y) {   // second row of a logical row: same pixels as the one above
      for (int32_t x = r.x; x < r.x + r.w; x++) row[x] = row[x - area.w];
      continue;
    }
    for (int32_t x = r.x; x < r.x + r.w; x++)
      row[x] = ((x & 1) && x > r.x) ? row[x - 1] : jellyPixel(n, (int16_t)(x >> 1), (int16_t)(y >> 1));
  }
  // Plankton: specks drifting up at three speeds, swaying, twinkling (jelly_v2.py's numbers in table steps).
  uint32_t t = f.ms / kJellyTickMs;
  for (int32_t i = 1; i <= kJellyPlankton; i++) {
    int8_t tw = sin8((uint8_t)(t * 7 + i * 77));
    if (tw <= -25) continue;
    int32_t lx = (37 * i % 120 + 6 * sin8((uint8_t)(t + i * 41)) / 127 + 120) % 120;
    int32_t ly = (53 * i % 115 - (int32_t)((t % 1472) * 20 * (1 + i % 3) >> 8)) % 115;
    if (ly < 0) ly += 115;
    uint16_t sc = pgm_read_word(kJellySpark + (tw < 64 ? 0 : 1 + i % 2));
    for (int32_t y = 2 * ly; y < 2 * ly + 2; y++)
      for (int32_t x = 2 * lx; x < 2 * lx + 2; x++)
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) {
          uint16_t* p = &buf[(y - area.y) * area.w + (x - area.x)];
          *p = add565(*p, sc);
        }
  }
}

Rect jellyBox(const Item&) { return {0, 0, kScreenW, kJellyBoxH}; }
// Every tick is a new picture over the whole box.
uint8_t jellyDirty(const Item& it, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  if (prev.ms / kJellyTickMs == cur.ms / kJellyTickMs) return 0;
  *out = *span = jellyBox(it);
  return 1;
}
void jellyDraw(const Item&, const Frame& f, uint16_t, Rect area, uint16_t* buf) { drawJelly(f, area, buf); }
}  // namespace

JellyPlace jellyPlace(uint32_t tick) {
  uint32_t g = (tick + kJellyPathStart) % kJellyPath;
  const int16_t* p = kJellyPathXYCS + g * 4;
  return {(uint8_t)(g % kJellyFrames), (int16_t)pgm_read_word(p), (int16_t)pgm_read_word(p + 1),
          (int16_t)pgm_read_word(p + 2), (int16_t)pgm_read_word(p + 3)};
}

void jellyUV(const JellyPlace& p, int16_t lx, int16_t ly, int32_t* u, int32_t* v) {
  int32_t dx = lx * 16 + 8 - p.x, dy = ly * 16 + 8 - p.y;   // Q4 from the pivot
  *u = ((p.c * dx + p.s * dy) >> 8) + kJellyPivotX * 256;
  *v = ((p.c * dy - p.s * dx) >> 8) + kJellyPivotY * 256;
}

SMALLTV_COMPONENT(jelly) = {"jelly", kKeyT, kKeyT, kCompOnce | kCompBoxed, (uint16_t)kJellyTickMs, jellyBox, jellyDirty, jellyDraw, nullptr};
