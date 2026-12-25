#pragma once
#include <stdint.h>
#include "render.h"

// What the generated-background features share, header only so no
// build list changes: a hash, value noise, a sine, RGB565, a scaled draw, boids and the face's state block. Integers
// only (the ESP8266 has no FPU). A stateless generator is a pure function of Frame.ms; a simulation starts where its
// face is entered and steps on from there (genSim).

static constexpr int16_t kGenBoxH = kPaintH;   // the picture fills every row (render.h)
constexpr Rect genBox() { return {0, 0, kScreenW, kGenBoxH}; }   // a function: a const Rect would sit in .rodata, RAM here

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) { return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)); }

// lowbias32 (Chris Wellons, public domain): every input bit moves every output bit.
inline uint32_t genHash(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
  return x;
}
inline uint32_t genHash2(int32_t x, int32_t y, uint32_t seed) { return genHash((uint32_t)x * 0x9E3779B1U ^ genHash((uint32_t)y + seed)); }

// 3f^2 - 2f^3, f and the result Q8 (0..256).
inline int32_t genSmooth(int32_t f) { return (f * f * (768 - 2 * f)) >> 16; }
// Value noise 0..255 at x (Q8 lattice units), one lattice value per integer.
inline int32_t genNoise1(int32_t x, uint32_t seed) {
  int32_t i = x >> 8, f = genSmooth(x & 255);
  int32_t a = genHash2(i, 0, seed) & 255, b = genHash2(i + 1, 0, seed) & 255;
  return a + (((b - a) * f) >> 8);
}
// Value noise 0..255 at (x, y), Q8 lattice units, bilinear between smoothed lattice values.
inline int32_t genNoise2(int32_t x, int32_t y, uint32_t seed) {
  int32_t i = x >> 8, j = y >> 8, fx = genSmooth(x & 255), fy = genSmooth(y & 255);
  int32_t a = genHash2(i, j, seed) & 255, b = genHash2(i + 1, j, seed) & 255;
  int32_t c = genHash2(i, j + 1, seed) & 255, d = genHash2(i + 1, j + 1, seed) & 255;
  int32_t top = a + (((b - a) * fx) >> 8), bot = c + (((d - c) * fx) >> 8);
  return top + (((bot - top) * fy) >> 8);
}

// A mountain skyline after mapgen4 (its mountains are distance from peaks): one peak per 24 columns, hashed place,
// height hMin..hMax and slope 0.75..1.25; a column's height is the highest of (peak - slope x distance) over the near
// peaks, roughened by a little fast noise so the crests are jagged. y[x] = the top row of the land, base - height.
inline void genPeaks(int16_t* y, int32_t n, uint32_t seed, int32_t base, int32_t hMin, int32_t hMax) {
  for (int32_t x = 0; x < n; x++) {
    int32_t top = 0, c = x / 24;
    for (int32_t j = c - 2; j <= c + 2; j++) {
      uint32_t h = genHash2(j, 1, seed);
      int32_t d = x - (j * 24 + (int32_t)(h % 24)), v = hMin + (int32_t)((h >> 8) % (uint32_t)(hMax - hMin + 1));
      v -= (d < 0 ? -d : d) * (3 + (int32_t)((h >> 16) % 3)) / 4;
      if (v > top) top = v;
    }
    y[x] = (int16_t)(base - top + genNoise1(x * 110, seed) * 3 / 255);
  }
}

// sin(2 pi p / 256) * 127, a parabola per half turn (within 6 % of the sine).
inline int32_t genSin(uint32_t p) {
  int32_t h = (int32_t)(p & 127), v = (h * (128 - h) * 127) >> 12;
  return (p & 128) ? -v : v;
}

// Per channel a + (b - a) * n / 256, n 0..256.
inline uint16_t genMix(uint16_t a, uint16_t b, int32_t n) {
  int32_t r = a >> 11, g = (a >> 5) & 63, bl = a & 31;
  r += (((b >> 11) - r) * n) >> 8; g += ((((b >> 5) & 63) - g) * n) >> 8; bl += (((b & 31) - bl) * n) >> 8;
  return (uint16_t)(r << 11 | g << 5 | bl);
}
// Colour at t (0..255) along a ramp of n (2..16) stops, evenly spaced, in flash.
inline uint16_t genRamp(const uint16_t* stops, uint8_t n, int32_t t) {
  t = t < 0 ? 0 : (t > 255 ? 255 : t);
  int32_t s = t * (n - 1), i = s >> 8;
  if (i >= n - 1) return pgm_read_word(stops + n - 1);
  return genMix(pgm_read_word(stops + i), pgm_read_word(stops + i + 1), s & 255);
}

// The part of an S x S logical pixel at (lx, ly) of box that lies in area, set to c.
template <int S> inline void genPut(Rect box, Rect area, uint16_t* buf, int32_t lx, int32_t ly, uint16_t c) {
  int32_t x0 = box.x + lx * S, y0 = box.y + ly * S;
  for (int32_t y = y0; y < y0 + S; y++) {
    if (y < area.y || y >= area.y + area.h || y < box.y || y >= box.y + box.h) continue;
    for (int32_t x = x0; x < x0 + S; x++)
      if (x >= area.x && x < area.x + area.w && x >= box.x && x < box.x + box.w) buf[(y - area.y) * area.w + (x - area.x)] = c;
  }
}
// Every pixel of box in area from px(lx, ly), called once per S x S logical pixel (the rest copies it).
template <int S, class F> inline void genScaled(Rect box, Rect area, uint16_t* buf, F px) {
  Rect r = clipRect(box, area);
  if (r.w <= 0) return;
  for (int32_t y = r.y; y < r.y + r.h; y++) {
    uint16_t* row = &buf[(y - area.y) * area.w - area.x];
    if (y > r.y && (y - box.y) % S) {
      for (int32_t x = r.x; x < r.x + r.w; x++) row[x] = row[x - area.w];
      continue;
    }
    int32_t ly = (y - box.y) / S;
    for (int32_t x = r.x; x < r.x + r.w; x++)
      row[x] = (x > r.x && (x - box.x) % S) ? row[x - 1] : px((x - box.x) / S, ly);
  }
}

// State (ADR-0005, 11-22 record). The face owns it, not the parser: the first item on a face whose component has
// kCompState gets one block of kGenBlock bytes when the face is entered and gives it back when the face is left.
// genFace (called by screenRender, the one place) sees an entry: the face's first stateful component changed. The
// bytes come from genMem() (the device: malloc / free, normalSetup); unset, one static block (studio, goldens, tests).
// No memory: the generator draws its plain background and genNoMem() counts it (/api/diag gen_nomem).
// ponytail: one size for every generator (the largest grid); size it per component if the heap gets short.
struct GenHead { uint32_t e, k, last, ready; };   // epoch, tick in it, the frame tick last stepped on, initialised
static constexpr uint32_t kGenStateMax = 3432;    // the largest state (sand): a 60 x 57 byte grid and 11 bytes, rounded up
static constexpr uint32_t kGenBlock = sizeof(GenHead) + kGenStateMax;
struct GenMem { void* (*take)(uint32_t n); void (*give)(void* p); };
inline GenMem& genMem() { static GenMem m{nullptr, nullptr}; return m; }
// stepCy: CPU cycles genSim spent in init/step since the caller last zeroed it (measurement mode, normal.cpp; 0 on a
// host). Read around the simulation only, so a frame's step separates from its per-pixel draw wherever genSim runs
// (a dirty-rect face steps in screenDirty, a full-frame face in its first band's screenRender).
struct GenSlot { void* p; uint8_t comp; uint16_t noMem; uint32_t stepCy; };
inline GenSlot& genSlot() { static GenSlot g{nullptr, kNoComponent, 0, 0}; return g; }
#ifdef ARDUINO
uint32_t genCycles();   // ESP.getCycleCount(), both cores (src/app/normal.cpp: Esp.h is L4); the Xtensa ccount asm did not build for RISC-V (SDC2)
#else
inline uint32_t genCycles() { return 0; }
#endif
inline uint16_t genNoMem() { return genSlot().noMem; }
inline void* genTake() {
  if (genMem().take) return genMem().take(kGenBlock);
#ifdef ARDUINO
  return nullptr;
#else
  alignas(8) static uint8_t b[kGenBlock];   // one block is all a face takes
  return b;
#endif
}
inline void genFace(const Screen& s) {
  uint8_t c = kNoComponent;
  for (uint8_t i = 0; i < s.n && i < kItemsMax; i++)
    if (componentFlags(s.items[i].t) & kCompState) { c = s.items[i].t; break; }
  GenSlot& g = genSlot();
  if (c == g.comp) return;
  if (g.p && genMem().give) genMem().give(g.p);
  g.p = nullptr; g.comp = c;
  if (c == kNoComponent) return;
  g.p = genTake();
  if (!g.p) { g.noMem++; return; }
  ((GenHead*)g.p)->ready = 0;
}
// The state T of item it at Frame.ms: on the first draw after the entry init(T*, e, k) at the entry tick (epoch e,
// tick k in it), then one step(T*, e, k) on each frame whose tick is new, init(T*, e + 1, 0) where an epoch ends. One step a frame
// at most, so a late frame runs the simulation slower, never a catch-up. The same rules and entry tick give the same
// progression on every host; a frame is not a function of Frame.ms. nullptr: no block (no memory), or the face's
// block belongs to an earlier stateful item (the second one on a face draws its plain background).
template <class T> inline T* genBody(GenHead* h) { return (T*)(void*)(h + 1); }
template <class T, class Init, class Step>
inline GenHead* genSim(const Item& it, uint32_t ms, uint32_t tickMs, uint32_t epoch, Init init, Step step) {
  static_assert(sizeof(T) <= kGenStateMax, "the state must fit the block");
  GenSlot& g = genSlot();
  if (!g.p || it.t != g.comp) return nullptr;
  GenHead* h = (GenHead*)g.p;
  T* s = genBody<T>(h);
  uint32_t tick = ms / tickMs;
  if (h->ready && tick == h->last) return h;
  uint32_t c0 = genCycles();
  if (!h->ready) { h->ready = 1; h->e = tick / epoch; h->k = tick % epoch; h->last = tick; init(s, h->e, h->k); }
  else {
    h->last = tick;
    if (++h->k >= epoch) { h->k = 0; h->e++; init(s, h->e, 0u); }
    else step(s, h->e, h->k);
  }
  g.stepCy += genCycles() - c0;
  return h;
}

// Boids (Craig Reynolds 1987): separation, alignment, cohesion, plus a steer toward (tx, ty) and away from the edges.
// Positions Q4 logical pixels, velocities Q4 per tick. In place, in index order (deterministic).
struct Boid { int16_t x, y, vx, vy; };
struct BoidRules {
  int16_t see, sep;          // neighbour and too-close radius, logical px
  uint8_t ali, coh, avoid;   // shifts: velocity matching 1/2^ali, pull to the centre 1/2^coh, separation 1/2^avoid
  uint8_t goal;              // pull toward (tx, ty), 1/2^goal; 0 = none
  int16_t vmin, vmax;        // speed, Q4 per tick (octagonal norm)
  int16_t w, h, margin;      // logical box; inside margin px of an edge a boid turns back (margin < 0: none)
  int16_t tx, ty;            // goal, logical px
  int8_t flee;               // 1: away from the goal instead
};
inline int32_t genNorm(int32_t x, int32_t y) {   // max + min/2 approximates sqrt(x^2 + y^2) within 12 %
  x = x < 0 ? -x : x; y = y < 0 ? -y : y;
  return x > y ? x + (y >> 1) : y + (x >> 1);
}
inline void boidsStep(Boid* b, uint8_t n, const BoidRules& r, uint32_t seed) {
  int32_t see2 = (int32_t)r.see * r.see * 256, sep2 = (int32_t)r.sep * r.sep * 256;
  for (uint8_t i = 0; i < n; i++) {
    Boid& a = b[i];
    int32_t cnt = 0, sx = 0, sy = 0, svx = 0, svy = 0, px = 0, py = 0;
    for (uint8_t j = 0; j < n; j++) {
      if (j == i) continue;
      int32_t dx = b[j].x - a.x, dy = b[j].y - a.y;
      if (dx > r.see * 16 || dx < -r.see * 16 || dy > r.see * 16 || dy < -r.see * 16) continue;
      int32_t d2 = dx * dx + dy * dy;
      if (d2 > see2) continue;
      cnt++; sx += dx; sy += dy; svx += b[j].vx; svy += b[j].vy;
      if (d2 < sep2) { px -= dx; py -= dy; }
    }
    int32_t ax = 0, ay = 0;
    if (cnt) {
      ax += ((svx / cnt - a.vx) >> r.ali) + ((sx / cnt) >> r.coh);
      ay += ((svy / cnt - a.vy) >> r.ali) + ((sy / cnt) >> r.coh);
    }
    ax += px >> r.avoid; ay += py >> r.avoid;
    if (r.goal) {
      int32_t gx = r.tx * 16 - a.x, gy = r.ty * 16 - a.y;
      if (r.flee) { gx = -gx; gy = -gy; }
      ax += gx >> r.goal; ay += gy >> r.goal;
    }
    if (r.margin >= 0) {
      int32_t m = r.margin * 16, turn = r.vmax >> 2;
      if (a.x < m) ax += turn; else if (a.x > r.w * 16 - m) ax -= turn;
      if (a.y < m) ay += turn; else if (a.y > r.h * 16 - m) ay -= turn;
    }
    uint32_t h = genHash(seed ^ (i * 0x45d9f3bU));   // a little wander, so a calm flock still ripples
    ax += (int32_t)(h & 1) - (int32_t)((h >> 1) & 1);
    ay += (int32_t)((h >> 2) & 1) - (int32_t)((h >> 3) & 1);
    int32_t vx = a.vx + ax, vy = a.vy + ay, s = genNorm(vx, vy);
    if (s > r.vmax) { vx = vx * r.vmax / s; vy = vy * r.vmax / s; }
    else if (s < r.vmin) { if (s == 0) { vx = r.vmin; vy = 0; } else { vx = vx * r.vmin / s; vy = vy * r.vmin / s; } }
    a.vx = (int16_t)vx; a.vy = (int16_t)vy;
    a.x = (int16_t)(a.x + vx); a.y = (int16_t)(a.y + vy);
  }
}
