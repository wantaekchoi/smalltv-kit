#include "ridges.h"

// The structure follows shan-shui-inf's index.html (names in brackets are its functions): a planner over world chunks
// [mountplanner, locmax, chadd], mountains as a grid of layers [Mount.mountain], low hills cut flat [flatMount],
// distant ranges [distMount], trees, houses and pagodas where [vegetate]'s rules put them, boats and water lines
// [boat01, water]. Screen px = 3 of its units. Every random choice is a hash of the object's id, so a band, a host and
// a tick always draw the same thing; world positions scroll with the tick.
namespace {
constexpr int32_t kL = 6, kC = 24;       // grid: layers (outline, then inward), columns (left to right)
constexpr int32_t kVeg = 16, kObj = 10;  // trees etc. per object; objects on the screen (the plan test sees at most 7)
constexpr int32_t kChunk = 80, kH = kGenBoxH, kDistBase = 116, kWash = 22;
enum : uint8_t { kMount, kFlat, kBoat, kNone = 0xFF };
enum : uint8_t { kRim, kTop, kMid, kFoot, kHouse, kPagoda };   // what grows (kRim before the fill: only its top shows)
const uint8_t kCap[6] PROGMEM = {4, 3, 5, 3, 1, 1};   // flash: .rodata is RAM here
constexpr uint16_t kPaperTop = rgb565(244, 238, 222), kPaperLow = rgb565(232, 222, 198), kInk = rgb565(28, 32, 34),
                   kDist = rgb565(150, 158, 160), kSeal = rgb565(196, 64, 48);

struct Veg { int8_t dx; uint8_t y, kind, size; };
struct Obj { int32_t id; int16_t x; uint8_t y, h, w, kind, seed, top, nveg; uint8_t g[kL][kC + 1]; Veg v[kVeg]; };
struct State { uint8_t n, ord[kObj]; Obj o[kObj]; };
static_assert(sizeof(State) <= kGenStateMax, "the plan must fit the face's block");

int32_t fdiv(int32_t a, int32_t b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }
int32_t imin(int32_t a, int32_t b) { return a < b ? a : b; }
int32_t imax(int32_t a, int32_t b) { return a > b ? a : b; }
uint32_t hsh(int32_t a, uint32_t b) { return genHash2(a, (int32_t)b, 0x5A17); }
uint16_t paper(int32_t y) { return genMix(kPaperTop, kPaperLow, y * 256 / kH); }

// Drawing into one band: a = the buffer's rect, c = the part of the box in it.
struct Pen { Rect a, c; uint16_t* buf; };
bool rowsMiss(const Pen& p, int32_t y0, int32_t y1) { return y1 < p.c.y || y0 >= p.c.y + p.c.h; }
uint16_t& at(const Pen& p, int32_t x, int32_t y) { return p.buf[(y - p.a.y) * p.a.w + (x - p.a.x)]; }
void put(const Pen& p, int32_t x, int32_t y, int32_t al) {
  if (al <= 0 || x < p.c.x || x >= p.c.x + p.c.w || y < p.c.y || y >= p.c.y + p.c.h) return;
  at(p, x, y) = genMix(at(p, x, y), kInk, al > 256 ? 256 : al);
}
void vspan(const Pen& p, int32_t x, int32_t y0, int32_t y1, int32_t al) {   // ink, rows y0..y1
  if (al <= 0 || x < p.c.x || x >= p.c.x + p.c.w) return;
  y0 = imax(y0, p.c.y); y1 = imin(y1, p.c.y + p.c.h - 1); al = imin(al, 256);
  for (int32_t y = y0; y <= y1; y++) at(p, x, y) = genMix(at(p, x, y), kInk, al);
}
void paperSpan(const Pen& p, int32_t x, int32_t y0, int32_t y1) {   // the white fill that hides what is behind
  if (x < p.c.x || x >= p.c.x + p.c.w) return;
  y0 = imax(y0, p.c.y); y1 = imin(y1, p.c.y + p.c.h - 1);
  for (int32_t y = y0; y <= y1; y++) at(p, x, y) = paper(y);
}
void line(const Pen& p, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t al) {   // a span per column: no gaps
  if (x0 > x1) { int32_t t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
  int32_t lo = imin(y0, y1), hi = imax(y0, y1), dx = x1 - x0;
  if (rowsMiss(p, lo, hi) || x1 < p.c.x || x0 >= p.c.x + p.c.w) return;
  if (!dx) { vspan(p, x0, lo, hi, al); return; }
  for (int32_t k = 0; k <= dx; k++) {
    int32_t ya = y0 + (y1 - y0) * (2 * k - 1) / (2 * dx), yb = y0 + (y1 - y0) * (2 * k + 1) / (2 * dx);
    ya = imax(lo, imin(hi, ya)); yb = imax(lo, imin(hi, yb));
    vspan(p, x0 + k, imin(ya, yb), imax(ya, yb), al);
  }
}
void dot(const Pen& p, int32_t x, int32_t y, int32_t rx, int32_t ry, int32_t al) {   // a filled ellipse [blob]
  if (rowsMiss(p, y - ry, y + ry)) return;
  for (int32_t dy = -ry; dy <= ry; dy++)
    for (int32_t dx = -rx; dx <= rx; dx++)
      if (dx * dx * ry * ry + dy * dy * rx * rx <= rx * rx * ry * ry + rx * ry) put(p, x + dx, y + dy, al);
}

// The grid. Layer j shrinks by p (1 - j / layers; a flat hill keeps 40 %) and sits a little lower.
int32_t pj(const Obj& o, int32_t j) { return 256 - j * (o.kind == kFlat ? 154 : 256) / kL; }
int32_t gx(const Obj& o, int32_t j, int32_t i) { return o.x + (2 * i - kC) * o.w * pj(o, j) / (2 * kC * 256); }
int32_t depth(const Obj& o) { return imax(120, imin(256, 120 + (o.y - 110) * 136 / 100)); }   // far = pale
int32_t crest(const Obj& o, int32_t x) {   // the outline (layer 0) at column x
  int32_t f = (x - (o.x - o.w / 2)) * kC * 256 / o.w;
  if (f <= 0) return o.g[0][0];
  if (f >= kC * 256) return o.g[0][kC];
  int32_t i = f >> 8;
  return o.g[0][i] + (o.g[0][i + 1] - o.g[0][i]) * (f & 255) / 256;
}

void grow(Obj& o, uint8_t* cnt, int32_t j, int32_t i, uint8_t kind, int32_t size, int32_t lift = 0) {
  if (o.nveg >= kVeg || cnt[kind] >= pgm_read_byte(&kCap[kind])) return;
  cnt[kind]++;
  o.v[o.nveg++] = {(int8_t)(gx(o, j, i) - o.x), (uint8_t)(o.g[j][i] - lift), kind, (uint8_t)imax(1, size)};
}
// [Mount.mountain / flatMount]: y = cos(x) noise(x, layer) h p (a flat hill: (cos 2x + 1) noise, cut at h), then
// [vegetate]'s rules at the grid points, with the same noise powers turned into thresholds (n^3 < 0.1: n < 0.46 ...).
void shape(Obj& o) {
  uint32_t sd = o.seed * 977u + 5;
  int32_t hoff = 0, top = 255;
  for (int32_t j = 0; j < kL; j++) {
    if (j) hoff += hsh(o.id, (uint32_t)j) % 3;
    for (int32_t i = 0; i <= kC; i++) {
      int32_t s = genSin((uint32_t)(i * 128 / kC)), a = i * 804 / kC + 2560, b = j * 38;
      int32_t n = (genNoise2(a, b, sd) * 2 + genNoise2(a * 2, b * 2, sd + 1)) / 3, up;
      if (o.kind == kFlat) up = imin(s * s / 127 * n * 2 * 34 / (127 * 255) * pj(o, j) / 256, o.h);
      else up = s * n * o.h / (127 * 255) * pj(o, j) / 256;
      int32_t y = imax(0, imin(255, o.y + hoff - up));
      o.g[j][i] = (uint8_t)y;
      top = imin(top, y);
    }
  }
  o.top = (uint8_t)imax(0, top - 24);
  o.nveg = 0;
  uint8_t cnt[6] = {};
  int32_t dep = depth(o);
  for (int32_t j = 0; j < kL; j++)
    for (int32_t i = 0; i <= kC; i++) {
      int32_t rel = o.h ? (o.y - o.g[j][i]) * 256 / o.h : 0, low = 256 - imin(rel, 256);   // smaller toward the peak
      uint32_t hr = hsh(o.id, (uint32_t)(200 + j * 32 + i));
      int32_t n = genNoise2(j * 85, i * 27, sd);
      if (o.kind == kFlat) {   // [flatDec]: trees and a pavilion on the cut top
        if (j || o.g[0][i] > o.y - o.h) continue;
        if (i == kC / 2 && o.seed % 3 == 0) grow(o, cnt, 0, i, kHouse, (8 + hr % 4) | 64, -2);
        else if (n < 110) grow(o, cnt, 0, i, hr & 1 ? kFoot : kTop, hr & 1 ? (10 + hr % 6) * dep / 256 : 3, -2);
        continue;
      }
      if (j && (i == 1 || i == kC - 1) && genNoise2(j * 85, i * 27, sd + 10) < 70)   // BOTT ARCH
        grow(o, cnt, j, i, kHouse, (6 + hr % 4) | (hr & 64));
      if (j == 1 && i == kC / 2 && o.seed % 12 == 0) grow(o, cnt, j, i, kPagoda, 8);   // TOP ARCH
      if ((i == 0 || i == kC) && n < 80) grow(o, cnt, j, i, kFoot, (10 + hr % 9) * dep / 256);   // BOTTOM
      if ((i & 1) && rel < 77 && n < 80) grow(o, cnt, j, i, kMid, (5 + low * 12 / 256 * (90 + hr % 166) / 256) * dep / 256);
      if (rel > 128 && genNoise2(j * 26, i * 26, sd + 2) < 110) grow(o, cnt, j, i, kTop, 3);   // TOP
      if (!j && rel > 51 && genNoise1(i * 53, sd + 3) < 110) grow(o, cnt, j, i, kRim, 2, 1);   // RIM
    }
}

// [mountplanner]: the peak noise's local maxima over a threshold [locmax] carry 1–3 rows of mountains, deeper rows
// lower on the screen and in front; a chunk with no group beside it is empty [planmtx 0]: a flat hill, a boat or
// open water. Groups are two chunks apart at least [chadd].
int32_t peak(int32_t c) { return (genNoise1(c * 90, 11) * 3 + genNoise1(c * 180, 12)) / 4; }
void clear(State* s) {
  s->n = 0;
  for (int32_t k = 0; k < kObj; k++) s->o[k].kind = kNone;
}
void plan(State* s, uint32_t tick) {
  int32_t sc = (int32_t)tick;   // ponytail: px scrolled = tick, wraps after 27 years of 400 ms ticks
  struct Want { int32_t id, x; uint8_t y, h, w, kind; };
  Want w[kObj];
  int32_t n = 0, c0 = fdiv(sc - 220, kChunk), c1 = fdiv(sc + 460, kChunk), v[16];
  for (int32_t c = c0 - 2; c <= c1 + 2; c++) v[c - c0 + 2] = peak(c);
  auto grp = [&](int32_t c) { int32_t k = c - c0 + 2; return v[k] > 110 && v[k] >= v[k - 1] && v[k] > v[k + 1]; };
  auto want = [&](int32_t id, int32_t x, int32_t y, int32_t h, int32_t ww, uint8_t kind) {
    int32_t span = kind == kBoat ? ww : ww * 5 / 8 + 12;
    if (x + span < 0 || x - span >= kScreenW || n >= kObj) return;
    w[n++] = {id, x, (uint8_t)y, (uint8_t)h, (uint8_t)ww, kind};
  };
  for (int32_t c = c0; c <= c1; c++) {
    int32_t mid = c * kChunk + kChunk / 2 - sc;
    if (grp(c)) {
      int32_t rows = 1 + genNoise1(c * 30, 13) * 3 / 256;
      for (int32_t r = 0; r < rows; r++) {
        uint32_t hr = hsh(c, (uint32_t)r + 1);
        int32_t y = 118 + r * 38 + (int32_t)((hr >> 8) % 14), h = 40 + (int32_t)((hr >> 19) % 60) + (v[c - c0 + 2] - 110) / 2;
        want(c * 8 + r, mid + (int32_t)(hr % 121) - 60, y, imin(h, y - 26), 100 + (int32_t)((hr >> 12) % 70), kMount);
      }
    } else if (!grp(c - 1) && !grp(c + 1)) {
      uint32_t he = hsh(c, 9);
      if (he % 3 == 0)
        want(c * 8 + 5, mid + (int32_t)((he >> 4) % 41) - 20, 196 + (int32_t)((he >> 10) % 14), 14 + (int32_t)((he >> 21) % 8),
             120 + (int32_t)((he >> 14) % 80), kFlat);
      else if (he % 3 == 1) {
        int32_t y = 166 + (int32_t)((he >> 10) % 44);   // [boat01] sca = y / 800: nearer, bigger
        want(c * 8 + 6, mid + (int32_t)((he >> 4) % 41) - 20, y, 0, 14 + (y - 160) / 4, kBoat);
      }
    }
  }
  bool used[kObj] = {};
  int8_t slot[kObj];
  for (int32_t i = 0; i < n; i++) {   // an object already planned keeps its grid, only its x moves
    slot[i] = -1;
    for (int32_t k = 0; k < kObj; k++)
      if (!used[k] && s->o[k].kind != kNone && s->o[k].id == w[i].id) { slot[i] = (int8_t)k; used[k] = true; s->o[k].x = (int16_t)w[i].x; break; }
  }
  for (int32_t k = 0; k < kObj; k++)
    if (!used[k]) s->o[k].kind = kNone;
  for (int32_t i = 0; i < n; i++) {
    if (slot[i] >= 0) continue;
    int32_t k = 0;
    while (used[k]) k++;
    used[k] = true; slot[i] = (int8_t)k;
    Obj& o = s->o[k];
    o.id = w[i].id; o.x = (int16_t)w[i].x; o.y = w[i].y; o.h = w[i].h; o.w = w[i].w; o.kind = w[i].kind;
    o.seed = (uint8_t)(hsh(o.id, 7) >> 24); o.nveg = 0; o.top = (uint8_t)imax(0, o.y - 16);
    if (o.kind != kBoat) shape(o);
  }
  s->n = (uint8_t)n;   // painter's order [chunkloader add]: far (higher) first; ties by id, not by slot
  for (int32_t i = 0; i < n; i++) {
    int32_t j = i;
    for (; j > 0; j--) {
      const Obj& a = s->o[s->ord[j - 1]];
      if (a.y < w[i].y || (a.y == w[i].y && a.id < w[i].id)) break;
      s->ord[j] = s->ord[j - 1];
    }
    s->ord[j] = (uint8_t)slot[i];
  }
}

void branch(const Pen& p, int32_t x, int32_t y, int32_t ang, int32_t len, int32_t dep, uint32_t h, int32_t al) {
  int32_t x2 = x + genSin((uint32_t)(ang + 64)) * len / 127, y2 = y + genSin((uint32_t)ang) * len / 127;
  line(p, x, y, x2, y2, (110 + dep * 40) * al / 256);
  if (!dep) { dot(p, x2, y2, 1, 1, 100 * al / 256); return; }   // a leaf clump at each tip
  uint32_t a = genHash(h), b = genHash(h + 1);
  branch(p, x2, y2, ang - 12 - (int32_t)(a % 14), len * 3 / 4, dep - 1, a, al);   // 0.1–0.2 pi off
  if (b & 3) branch(p, x2, y2, ang + 12 + (int32_t)(b % 14), len * 3 / 4, dep - 1, b, al);   // most fork in two
}
void storey(const Pen& p, int32_t x, int32_t yb, int32_t hw, int32_t wall, int32_t al) {   // [box] + [roof]
  for (int32_t xx = x - hw + 1; xx < x + hw; xx++) paperSpan(p, xx, yb - wall, yb);
  vspan(p, x - hw + 1, yb - wall, yb, 180 * al / 256); vspan(p, x + hw - 1, yb - wall, yb, 180 * al / 256);
  line(p, x - hw + 1, yb, x + hw - 1, yb, 120 * al / 256);
  line(p, x - hw - 2, yb - wall - 1, x + hw + 2, yb - wall - 1, 230 * al / 256);   // eaves past the wall
  line(p, x - hw + 1, yb - wall - 2, x + hw - 1, yb - wall - 2, 230 * al / 256);
  put(p, x - hw - 3, yb - wall - 2, 200 * al / 256); put(p, x + hw + 3, yb - wall - 2, 200 * al / 256);   // turned up
}
void tree(const Pen& p, const Obj& o, const Veg& v, int32_t al) {
  int32_t x = o.x + v.dx, y = v.y, s = v.size;
  if (rowsMiss(p, y - 26, y + 3)) return;
  uint32_t h = hsh(o.id * 31 + v.dx, v.y);
  if (v.kind == kRim || v.kind == kTop) {   // [tree02]: a few upright leaf blobs, roughly gaussian round the point
    for (int32_t k = 0; k < s + (v.kind == kTop); k++) {
      uint32_t hk = genHash(h + (uint32_t)k);
      int32_t ox = ((int32_t)(hk & 7) + (int32_t)(hk >> 3 & 7) - 7) * 2 / 3, oy = ((int32_t)(hk >> 6 & 3) - 2);
      dot(p, x + ox, y - 2 + oy, 1, 1 + (int32_t)(hk >> 13 & 1), 190 * al / 256);
    }
  } else if (v.kind == kMid) {   // [tree01]: a trunk and leaf strokes, wide below, narrow on top (a fir)
    line(p, x, y, x, y - s, 150 * al / 256);
    for (int32_t i = s / 4; i < s; i += 2) dot(p, x + (int32_t)(h >> i & 1), y - i, (s - i) * 2 / 5 + 1, 0, 150 * al / 256);
    put(p, x, y - s - 1, 120 * al / 256);
  } else if (v.kind == kFoot) {   // [tree08]'s fracTree, two levels deep, leaning a little
    branch(p, x, y, 192 + (int32_t)(h % 21) - 10, s / 2, 2, h, al);
  } else if (v.kind == kHouse) {   // [arch02]: one or two storeys, each 0.85 of the one below
    int32_t hw = (s & 63) / 2;
    for (int32_t k = 0; k <= (s >> 6 & 1); k++, hw = hw * 7 / 8) storey(p, x, y - k * 6, hw, 3, al);
  } else {   // [arch03] pagoda: five storeys and a spire (no switch: its jump table would sit in RAM)
    int32_t hw = s / 2, yb = y;
    for (int32_t k = 0; k < 5; k++, yb -= 4, hw = imax(1, hw * 85 / 100)) storey(p, x, yb, hw, 2, al);
    vspan(p, x, yb - 3, yb, 220 * al / 256);
  }
}
// [texture]: strokes between two layers, most on the flanks (its dis()), wobbling more on the outer layers.
void texture(const Pen& p, const Obj& o, int32_t dep) {
  int32_t T = o.kind == kFlat ? 10 + o.w / 16 : 14 + o.w / 6;
  for (int32_t s = 0; s < T; s++) {
    uint32_t hs = hsh(o.id, 100 + (uint32_t)s);
    int32_t lp = s * (kL - 1) * 256 / T, l0 = lp >> 8, l1 = imin(l0 + 1, kL - 1), f = lp & 255;
    int32_t side = (int32_t)((hs >> 1) % (kC / 3 + 1)), mid = (hs & 1) ? kC - side : side;
    int32_t hl = 1 + (int32_t)((hs >> 8) % (kC / 5)), a = imax(mid - hl, 0), b = imin(mid + hl, kC);
    int32_t lo = 255, hi = 0, amp = 3 * 256 / (lp + 256);
    for (int32_t c = a; c <= b; c++) {
      lo = imin(lo, imin(o.g[l0][c], o.g[l1][c]));
      hi = imax(hi, imax(o.g[l0][c], o.g[l1][c]));
    }
    if (rowsMiss(p, lo - amp, hi + amp)) continue;
    int32_t al = (50 + (int32_t)((hs >> 16) % 100)) * dep / 256, px = 0, py = 0;
    for (int32_t c = a; c <= b; c++) {
      int32_t xa = gx(o, l0, c), x = xa + (gx(o, l1, c) - xa) * f / 256 + (genNoise1(c * 96, hs) - 128) * amp / 128;
      int32_t y = o.g[l0][c] + (o.g[l1][c] - o.g[l0][c]) * f / 256 + (genNoise1(c * 96, hs + 1) - 128) * amp / 128;
      if (c > a) line(p, px, py, x, y, al * (64 + genSin((uint32_t)((c - a) * 128 / (b - a + 1)))) / 192);   // tapered
      px = x; py = y;
    }
  }
}
void mountain(const Pen& p, const Obj& o) {
  if (rowsMiss(p, o.top, o.y + 16)) return;
  int32_t dep = depth(o), x0 = o.x - o.w / 2, foot = o.kind == kFlat ? 7 : 13;
  for (uint8_t k = 0; k < o.nveg; k++)
    if (o.v[k].kind == kRim) tree(p, o, o.v[k], dep);
  for (int32_t x = imax(x0, p.c.x); x <= imin(x0 + o.w, p.c.x + p.c.w - 1); x++) {
    int32_t t = (x - x0) * 256 / o.w, cy = crest(o, x), cn = crest(o, x + 1);
    int32_t bot = o.y + foot * (256 - (2 * t - 256 < 0 ? 256 - 2 * t : 2 * t - 256)) / 256;
    paperSpan(p, x, cy, bot);
    for (int32_t y = imax(cy, p.c.y); y <= imin(imin(cy + kWash, bot), p.c.y + p.c.h - 1); y++)   // a pale wash under the ridge
      at(p, x, y) = genMix(at(p, x, y), kDist, (kWash + cy - y) * 70 * dep / (kWash * 256));
    // [stroke]: width sin(pi t) with noise, widest mid-slope, thin at the feet
    int32_t th = genSin((uint32_t)(t / 2)) * (64 + genNoise1((x - o.x) * 48, o.seed + 7u)) / (127 * 96);
    vspan(p, x, imin(cy, cn), imax(cy, cn) + th, 210 * dep / 256);
  }
  texture(p, o, dep);
  for (uint8_t k = 0; k < o.nveg; k++)
    if (o.v[k].kind != kRim) tree(p, o, o.v[k], dep);
}
// [water]: broken horizontal lines at a mountain's foot or under a boat, fading at both ends.
void water(const Pen& p, const Obj& o) {
  int32_t yk = o.y - 4, lines = o.kind == kBoat ? 2 : 4;
  for (int32_t k = 0; k < lines; k++) {
    uint32_t hk = hsh(o.id, 40 + (uint32_t)k);
    yk += 1 + (int32_t)(hk % 3) + (o.kind == kBoat ? 3 : 0);
    if (rowsMiss(p, yk, yk)) continue;
    int32_t len = o.kind == kBoat ? o.w * 2 / 3 + (int32_t)((hk >> 4) % 6) : o.w / 4 + (int32_t)((hk >> 4) % (o.w / 4 + 1));
    int32_t xc = o.x + (int32_t)((hk >> 12) % (o.w / 4 + 1)) - o.w / 8, al = 60 + (int32_t)((hk >> 20) % 70);
    for (int32_t x = imax(xc - len, p.c.x); x <= imin(xc + len, p.c.x + p.c.w - 1); x++)
      if (genNoise1((x - o.x) * 64, o.seed + (uint32_t)k) >= 80)
        put(p, x, yk, al * genSin((uint32_t)((x - xc + len) * 128 / (2 * len + 1))) / 127);
  }
}
void boat(const Pen& p, const Obj& o) {   // [boat01]: a hull between two sin^0.5 curves, a boatman with a pole
  if (rowsMiss(p, o.y - 10, o.y + 12)) return;
  int32_t L = o.w, dir = (o.seed & 1) ? -1 : 1, x0 = o.x - dir * L / 2, deck = o.y;
  for (int32_t k = 0; k <= L; k++) {
    int32_t s = genSin((uint32_t)(k * 128 / L));
    s = s * (254 - s) / 127;
    vspan(p, x0 + dir * k, o.y + s * 2 / 127, o.y + s * 4 / 127, 200);
    if (k == L / 5) deck = o.y + s * 2 / 127;
  }
  int32_t mx = x0 + dir * (L / 5);
  line(p, mx, deck - 1, mx, deck - 6, 200);
  dot(p, mx, deck - 7, 1, 0, 220);   // [hat02]: a wide flat hat
  line(p, mx + dir, deck - 5, mx - dir * 6, deck + 7, 150);
}
// [distMount]: pale ranges, a noise ridge under a sin^0.5 envelope, grey by noise along x, no outline; they lie
// behind everything and scroll at half speed.
void distant(const Pen& p, int32_t sc) {
  if (rowsMiss(p, kDistBase - 60, kDistBase + 10)) return;
  for (int32_t x = p.c.x; x < p.c.x + p.c.w; x++) {
    int32_t xd = x + sc / 2, up = 0;
    for (int32_t s = 0; s < 2; s++) {
      int32_t k = fdiv(xd - s * 75, 150), t = xd - s * 75 - k * 150;
      uint32_t hk = hsh(k, 60 + (uint32_t)s);
      if (!(hk & 3)) continue;
      int32_t e = genSin((uint32_t)(t * 128 / 150));
      e = e * (254 - e) / 127;
      up = imax(up, (22 + (int32_t)((hk >> 2) % 34)) * genNoise1(xd * 4, 61 + (uint32_t)s) / 255 * e / 127);
    }
    if (up < 1) continue;
    int32_t top = kDistBase - up, bot = kDistBase + 10;   // into the mist: paper at the foot
    int32_t shade = 90 + genNoise1(xd * 12, 64) * 90 / 255;
    for (int32_t y = imax(top, p.c.y); y <= imin(bot, p.c.y + p.c.h - 1); y++)
      at(p, x, y) = genMix(paper(y), kDist, shade * (bot - y) / (bot - top));
  }
}
void seal(const Pen& p) {   // the red chop, fixed on the paper
  for (int32_t y = imax(100, p.c.y); y <= imin(109, p.c.y + p.c.h - 1); y++)
    for (int32_t x = imax(224, p.c.x); x <= imin(231, p.c.x + p.c.w - 1); x++)
      at(p, x, y) = ((x == 227 && y > 101 && y < 108) || (y == 104 && x > 225)) ? genMix(kSeal, kPaperTop, 160) : kSeal;
}

State* state(const Item& it, uint32_t tick) {   // the block holds the tick's plan; nullptr: no block
  GenSlot& g = genSlot();
  if (!g.p || it.t != g.comp) return nullptr;
  GenHead* h = (GenHead*)g.p;
  State* s = genBody<State>(h);
  if (!h->ready) { clear(s); h->ready = 1; h->last = tick + 1; }
  if (h->last != tick) { uint32_t c0 = genCycles(); h->last = tick; plan(s, tick); g.stepCy += genCycles() - c0; }   // the step (gen_kit.h stepCy)
  return s;
}

void ridgesDraw(const Item& it, const Frame& f, uint16_t, Rect area, uint16_t* buf) {
  Rect r = clipRect(genBox(), area);
  if (r.w <= 0) return;
  uint32_t tick = f.ms / kRidgesTickMs;
  Pen p{area, r, buf};
  for (int32_t y = r.y; y < r.y + r.h; y++) {
    uint16_t c = paper(y);
    for (int32_t x = r.x; x < r.x + r.w; x++) at(p, x, y) = c;
  }
  distant(p, (int32_t)tick);
  if (State* s = state(it, tick)) {
    for (uint8_t i = 0; i < s->n; i++)
      if (s->o[s->ord[i]].kind != kFlat) water(p, s->o[s->ord[i]]);
    for (uint8_t i = 0; i < s->n; i++) {
      const Obj& o = s->o[s->ord[i]];
      if (o.kind == kBoat) boat(p, o);
      else mountain(p, o);
    }
  }
  seal(p);
}

Rect ridgesBox(const Item&) { return genBox(); }
uint8_t ridgesDirty(const Item& it, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  if (prev.ms / kRidgesTickMs == cur.ms / kRidgesTickMs) return 0;
  *out = *span = ridgesBox(it);
  return 1;
}
}  // namespace

RidgesCount ridgesCount(uint32_t tick, void* block) {
  State* s = (State*)block;
  clear(s);
  plan(s, tick);
  RidgesCount c{};
  for (uint8_t i = 0; i < s->n; i++) {
    const Obj& o = s->o[s->ord[i]];
    (o.kind == kMount ? c.mount : o.kind == kFlat ? c.flat : c.boat)++;
    for (uint8_t k = 0; k < o.nveg; k++) (o.v[k].kind == kHouse ? c.house : o.v[k].kind == kPagoda ? c.pagoda : c.tree)++;
  }
  return c;
}

SMALLTV_COMPONENT(ridges) = {"ridges", kKeyT, kKeyT, kCompOnce | kCompBoxed | kCompState, (uint16_t)kRidgesTickMs, ridgesBox, ridgesDirty, ridgesDraw, nullptr};
