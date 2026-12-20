#include "fish.h"

namespace {
struct State { Boid b[kFishN]; };

// Water from the surface down, then the floor: deep water by night, a sunlit shallow by day (render.h uiThemeLight;
// the kelp, the fish and the face's clock, then in the light fg, stay readable on it).
const uint16_t kWater[2][4] PROGMEM = {{rgb565(60, 160, 200), rgb565(20, 90, 140), rgb565(8, 46, 84), rgb565(4, 24, 48)},
                                       {rgb565(178, 232, 240), rgb565(120, 206, 222), rgb565(70, 168, 196), rgb565(44, 128, 164)}};
const uint16_t kSand[2][2] PROGMEM = {{rgb565(200, 176, 120), rgb565(120, 100, 64)},
                                      {rgb565(236, 214, 160), rgb565(196, 168, 112)}};
// A school's colours: body, belly, pattern and fins.
const uint16_t kFishPal[8][3] PROGMEM = {
    {rgb565(255, 130, 50), rgb565(255, 220, 190), rgb565(250, 250, 245)}, {rgb565(255, 214, 60), rgb565(255, 245, 190), rgb565(40, 40, 50)},
    {rgb565(120, 200, 255), rgb565(225, 245, 255), rgb565(20, 60, 140)},  {rgb565(170, 180, 190), rgb565(235, 240, 245), rgb565(50, 60, 80)},
    {rgb565(220, 50, 60), rgb565(255, 200, 190), rgb565(255, 240, 200)},  {rgb565(120, 200, 90), rgb565(230, 250, 180), rgb565(40, 90, 40)},
    {rgb565(140, 100, 220), rgb565(220, 200, 255), rgb565(255, 220, 90)}, {rgb565(60, 60, 70), rgb565(200, 200, 210), rgb565(250, 250, 250)}};
// fishdraw (Lingdong Huang, MIT) body outlines, half height Q8 at t = i / 16 from the snout to the tail root: its
// curve type 0 sin(t pi) and type 1 bean(1 - t), the snout blunt and the back tapering.
const uint8_t kFishBodyCurve[2][17] PROGMEM = {
    {0, 50, 98, 142, 180, 212, 236, 250, 255, 250, 236, 212, 180, 142, 98, 50, 0},
    {0, 160, 209, 235, 249, 254, 253, 248, 238, 226, 211, 193, 174, 151, 124, 88, 0}};
// fishdraw's six tail fins: ray length Q8 at t = i / 16 across the fan, top to bottom (0 wavy, 1 round, 2 forked,
// 3 notched, 4 slanted, 5 lunate).
const uint8_t kFishTail[6][17] PROGMEM = {
    {212, 236, 252, 254, 243, 221, 196, 177, 170, 177, 196, 221, 243, 254, 252, 236, 212},
    {128, 152, 176, 198, 218, 234, 245, 253, 255, 253, 245, 234, 218, 198, 176, 152, 128},
    {255, 251, 239, 221, 195, 164, 129, 91, 51, 91, 129, 164, 195, 221, 239, 251, 255},
    {255, 240, 226, 212, 201, 191, 184, 180, 178, 180, 184, 191, 201, 212, 226, 240, 255},
    {255, 219, 185, 156, 130, 110, 94, 84, 79, 78, 82, 88, 97, 108, 119, 130, 140},
    {255, 182, 159, 144, 133, 125, 119, 116, 115, 116, 119, 125, 133, 144, 159, 182, 255}};
constexpr uint16_t kLight = rgb565(170, 235, 255), kEye = rgb565(10, 20, 30), kKelp = rgb565(30, 110, 60),
                   kKelpLit = rgb565(70, 160, 80), kBubble = rgb565(200, 240, 255), kFood = rgb565(170, 110, 60);

// see, sep, ali, coh, avoid, goal, vmin, vmax, w, h, margin, tx, ty, flee (in flash: a local aggregate would copy
// from .rodata, which is RAM here)
const BoidRules kRules PROGMEM = {22, 10, 2, 7, 2, 8, 8, 19, kFishW, kFishH, 12, 0, 0, 0};

// Epoch start: the school off one side, swimming in. Later (the face entered mid-epoch): already inside the tank.
void init(State* s, uint32_t e, uint32_t k) {
  bool left = e & 1;
  for (uint8_t i = 0; i < kFishN; i++) {
    uint32_t h = genHash(e * 7919 + i);
    int32_t x = k ? 20 + (int32_t)((h >> 24) % 80) : (left ? -10 - (int32_t)(h % 24) : kFishW + 10 + (int32_t)(h % 24));
    s->b[i].x = (int16_t)(x * 16);
    s->b[i].y = (int16_t)((25 + (int32_t)((h >> 8) % 60)) * 16);
    s->b[i].vx = (int16_t)(left ? 12 : -12);
    s->b[i].vy = (int16_t)((int32_t)((h >> 16) % 7) - 3);
  }
}

void step(State* s, uint32_t e, uint32_t k) {
  BoidRules r = pgmGet(&kRules);
  r.tx = (int16_t)(60 + (40 * genSin(k * 2 + e * 50)) / 127);   // a slow wander round the tank
  r.ty = (int16_t)(55 + (30 * genSin(k * 3 + 64)) / 127);
  if (k >= kFishFeedFrom && k < kFishFeedTo) { fishFood(e, k, &r.tx, &r.ty); r.goal = 5; }
  if (k >= kFishScatter) { r.flee = 1; r.goal = 6; r.margin = -1; r.vmax = 30; r.tx = 60; r.ty = 57; }
  boidsStep(s->b, kFishN, r, genHash(e * 31 + k));
}

uint16_t water(int32_t lx, int32_t ly, uint32_t t, uint8_t day) {
  int32_t floorY = 104 + (3 * genSin((uint32_t)lx * 3 + 40)) / 127;
  int32_t c = genSin((uint32_t)(lx * 6 + t * 5 + genSin((uint32_t)(ly * 4 + t * 3)) / 4)) +
              genSin((uint32_t)(ly * 7 - t * 4 + genSin((uint32_t)(lx * 5 - t * 2)) / 4));
  c = c < 0 ? -c : c;
  int32_t light = c < 40 ? (40 - c) * 6 : 0;   // the caustic net: thin bright lines where the two ripples cancel
  uint16_t col;
  if (ly >= floorY) {
    col = genRamp(kSand[day], 2, (ly - floorY) * 24);
    return genMix(col, kLight, light / 3);
  }
  for (int32_t k = 0; k < 4; k++) {   // kelp: four strands from the floor, swaying more toward the tip
    int32_t x0 = 12 + k * 31, top = 50 + (k * 17) % 30;
    if (ly < top) continue;
    int32_t sway = ((genSin((uint32_t)(ly * 6 + t * 4 + k * 60)) * (floorY - ly)) >> 7) / 20;
    int32_t d = lx - x0 - sway;
    if (d >= -1 && d <= 0) return d ? kKelp : kKelpLit;
  }
  col = genRamp(kWater[day], 4, ly * 255 / kFishH);
  int32_t fade = 255 - ly * 2;                   // the light is strongest near the surface
  return genMix(col, kLight, (light * (fade < 40 ? 40 : fade)) >> 9);
}

uint32_t isqrt(uint32_t v) {
  uint32_t r = 0;
  for (uint32_t b = 1u << 30; b; b >>= 2) {
    if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1;
  }
  return r;
}
// fishdraw rndtri(a, b, c): a triangle density from a to c peaking at b, from 16 random bits.
int32_t rndtri(int32_t a, int32_t b, int32_t c, uint32_t h) {
  int32_t r = (int32_t)((h & 0xFFFF) * (uint32_t)(c - a) >> 16);
  return r < b - a ? a + (int32_t)isqrt((uint32_t)(r * (b - a))) : c - (int32_t)isqrt((uint32_t)((c - a - r) * (c - b)));
}
int32_t lerp17(const uint8_t* tab, int32_t t) {   // a 17-entry table in flash at t (Q8, 0..256)
  int32_t i = t >> 4, f = t & 15;
  if (i >= 16) return pgm_read_byte(tab + 16);
  int32_t a = pgm_read_byte(tab + i), b = pgm_read_byte(tab + i + 1);
  return a + (b - a) * f / 16;
}

// One school's species (fishdraw generate_params, scaled: its 350-unit body is this kit's 116 Q4): sizes Q4 logical
// px, then shape choices. Worked out from the epoch each frame, so it costs no state.
struct Species {
  int16_t half, height, tail, dorsal, anal;   // body half length, half height, tail and fin heights
  uint8_t curve, amount, tailType, pattern, stripe, pal, d0, d1, a0, a1;   // amount Q8; fin spans t Q8
  uint32_t seed;
};
Species species(uint32_t e) {
  uint32_t h = genHash(e * 2654435761U + 17);
  auto rnd = [&h]() { h = genHash(h); return h; };
  Species p;
  p.half = (int16_t)rndtri(33, 58, 70, rnd());          // body_length 200 / 350 / 420
  p.height = (int16_t)rndtri(15, 30, 50, rnd());        // body_height 45 / 90 / 150
  p.tail = (int16_t)rndtri(17, 25, 48, rnd());          // tail_length 50 / 75 / 180 (capped: the fish's box)
  p.dorsal = (int16_t)rndtri(5, 15, 30, rnd());         // dorsal_length 30 / 90 / 180, halved (rays slant)
  p.anal = (int16_t)rndtri(3, 8, 13, rnd());            // anal_length 20 / 50 / 80, halved
  p.curve = (uint8_t)(rnd() & 1);
  p.amount = (uint8_t)rndtri(128, 218, 251, rnd());     // body_curve_amount 0.5 / 0.85 / 0.98
  p.tailType = (uint8_t)(rnd() % 6);
  p.pattern = (uint8_t)(rnd() % 4);                     // none, dots, blotches, stripes
  p.stripe = (uint8_t)rndtri(16, 24, 40, rnd());        // stripe width (fishdraw 30 px x pattern_scale: sub-pixel here)
  p.pal = (uint8_t)(rnd() % 8);
  bool tall = rnd() & 1;                                // dorsal_type: long and low, or short and high
  p.d0 = (uint8_t)(rndtri(tall ? 11 : 7, tall ? 12 : 8, tall ? 16 : 15, rnd()) * 8);   // point 0..31 of 32, Q8
  p.d1 = (uint8_t)(rndtri(tall ? 19 : 20, tall ? 21 : 27, tall ? 24 : 28, rnd()) * 8);
  if (tall) p.dorsal = (int16_t)(p.dorsal * 3 / 2);
  p.a0 = (uint8_t)(rndtri(16, 19, 23, rnd()) * 8);
  p.a1 = (uint8_t)(rndtri(25, 29, 31, rnd()) * 8);
  p.seed = rnd();
  return p;
}
// A fin's height at t (Q8) along the body, fishdraw's sin(s pi)^0.5 over its span d0..d1; 0 outside.
int32_t fin(int32_t t, uint8_t d0, uint8_t d1, int32_t len) {
  if (t <= d0 || t >= d1) return 0;
  return len * (int32_t)isqrt((uint32_t)genSin((uint32_t)((t - d0) * 128 / (d1 - d0))) * 127) / 127;
}

// One fish of the school: the species' body outline, fins and tail (which wags), belly, pattern, an eye.
void drawFish(const Boid& b, const Species& p, uint8_t i, uint32_t t, Rect area, uint16_t* buf) {
  int32_t n = genNorm(b.vx, b.vy);
  if (n == 0) n = 1;
  int32_t c = b.vx * 256 / n, s = b.vy * 256 / n, cx = b.x >> 4, cy = b.y >> 4;
  int32_t wag = (genSin(t * 48 + i * 37) * 10) / 127;   // Q4
  uint16_t body = pgm_read_word(&kFishPal[p.pal][0]), belly = pgm_read_word(&kFishPal[p.pal][1]),
           mark = pgm_read_word(&kFishPal[p.pal][2]);
  int32_t B = p.half, ext = (B + p.tail) / 16 + 1, top = (p.height + p.dorsal * 3 / 2) / 16 + 1;
  if (top > ext) ext = top;
  int32_t lx0 = area.x / 2, lx1 = (area.x + area.w - 1) / 2, ly0 = area.y / 2, ly1 = (area.y + area.h - 1) / 2;
  for (int32_t ly = cy - ext; ly <= cy + ext; ly++) {
    if (ly < ly0 || ly > ly1 || ly < 0 || ly >= kFishH) continue;
    for (int32_t lx = cx - ext; lx <= cx + ext; lx++) {
      if (lx < lx0 || lx > lx1 || lx < 0 || lx >= kFishW) continue;
      int32_t dx = lx * 16 + 8 - b.x, dy = ly * 16 + 8 - b.y;
      int32_t u = (dx * c + dy * s) >> 8, v = (dy * c - dx * s) >> 8;   // Q4, u along the heading
      if (c < 0) v = -v;   // mirrored, not rolled over: the back stays up whichever way it swims
      int32_t col = -1;
      if (u >= -B && u <= B) {
        int32_t tb = (B - u) * 256 / (2 * B);   // 0 snout .. 256 tail root
        int32_t hw = p.height * (256 - p.amount + p.amount * lerp17(kFishBodyCurve[p.curve], tb) / 256) / 256;
        if (v >= -hw && v <= hw) {
          col = v > hw / 3 ? belly : body;
          int32_t ex = u - B * 5 / 8, ey = v + p.height * 3 / 10;
          if (p.pattern == 1 && (genHash2((u + 256) >> 4, (v + 256) >> 4, p.seed + i) & 3) == 0) col = mark;
          if (p.pattern == 2 && genNoise2((u + 256) * 8, (v + 256) * 8, p.seed + i) < 80) col = mark;
          if (p.pattern == 3 && ((u + 256 + genNoise1((v + 256) * 16, p.seed) / 32) / p.stripe) % 2) col = mark;
          if (ex >= -8 && ex < 8 && ey >= -8 && ey < 8) col = kEye;
        } else if (v < -hw && -v - hw <= fin(tb, p.d0, p.d1, p.dorsal)) col = mark;
        else if (v > hw && v - hw <= fin(tb, p.a0, p.a1, p.anal)) col = mark;
      }
      if (col < 0 && u < -B) {   // the tail fan off the root, rays within 0.6 rad of the axis
        int32_t uu = -B - u, vv = v - wag * uu / 48, half = uu * 11 / 16 + 3;
        if (vv >= -half && vv <= half && uu <= p.tail) {
          int32_t ft = (vv + half) * 256 / (2 * half);
          if (genNorm(uu, vv) <= p.tail * lerp17(kFishTail[p.tailType], ft) / 256) col = body;
        }
      }
      if (col >= 0) genPut<2>(genBox(), area, buf, lx, ly, (uint16_t)col);
    }
  }
}

GenHead* school(const Item& it, uint32_t ms) { return genSim<State>(it, ms, kFishTickMs, kFishEpoch, init, step); }

void fishDraw(const Item& it, const Frame& f, uint16_t, Rect area, uint16_t* buf) {
  uint32_t t = f.ms / kFishTickMs;
  uint8_t day = uiThemeLight(f);
  genScaled<2>(genBox(), area, buf, [t, day](int32_t lx, int32_t ly) { return water(lx, ly, t, day); });
  for (uint32_t i = 0; i < 7; i++) {   // bubbles from two spots on the floor, wobbling up
    int32_t ly = 104 - (int32_t)((t * (2 + i % 3) + i * 41) % 104);
    int32_t lx = (i & 1 ? 30 : 92) + (int32_t)(i % 3) * 2 + (2 * genSin(t * 9 + i * 50)) / 127;
    genPut<2>(genBox(), area, buf, lx, ly, kBubble);
  }
  GenHead* h = school(it, f.ms);
  if (!h) return;
  const Boid* b = genBody<State>(h)->b;
  uint32_t e = h->e, k = h->k;
  if (k >= kFishFeedFrom && k < kFishFeedTo) {
    int16_t fx, fy;
    fishFood(e, k, &fx, &fy);
    for (int32_t j = 0; j < 5; j++)
      genPut<2>(genBox(), area, buf, fx + (3 * genSin(j * 51 + k * 4)) / 127, fy - j * 2 + (j & 1), kFood);
  }
  Species p = species(e);
  for (uint8_t i = 0; i < kFishN; i++) drawFish(b[i], p, i, t, area, buf);
}

Rect fishBox(const Item&) { return genBox(); }
uint8_t fishDirty(const Item& it, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  if (prev.ms / kFishTickMs == cur.ms / kFishTickMs) return 0;
  *out = *span = fishBox(it);
  return 1;
}
}  // namespace

void fishFood(uint32_t e, uint32_t k, int16_t* x, int16_t* y) {
  *x = (int16_t)(25 + genHash(e * 13 + 5) % 70);
  int32_t sink = 4 + (int32_t)(k - kFishFeedFrom) / 4;
  *y = (int16_t)(sink > 95 ? 95 : sink);
}

const Boid* fishSchool(const Item& it, uint32_t ms) {
  GenHead* h = school(it, ms);
  return h ? genBody<State>(h)->b : nullptr;
}

SMALLTV_COMPONENT(fish) = {"fish", kKeyT, kKeyT, kCompOnce | kCompBoxed | kCompState | kCompLightPic, (uint16_t)kFishTickMs, fishBox, fishDirty, fishDraw, nullptr};
