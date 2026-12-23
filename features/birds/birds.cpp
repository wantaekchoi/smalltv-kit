#include "birds.h"
#include "sun.h"

namespace {
// b: the flock. x0..x1, y0..y1: logical px the last step's birds covered before and after it; all after an init.
struct State { Boid b[kBirdsN]; int16_t x0, y0, x1, y1; };
void flockBox(State* s) {   // a bird's points reach 2 logical px from its centre (kBirdPts); 3 for rounding
  for (uint8_t i = 0; i < kBirdsN; i++) {
    int16_t x = (int16_t)(s->b[i].x >> 4), y = (int16_t)(s->b[i].y >> 4);
    if (x - 3 < s->x0) s->x0 = (int16_t)(x - 3);
    if (x + 3 > s->x1) s->x1 = (int16_t)(x + 3);
    if (y - 3 < s->y0) s->y0 = (int16_t)(y - 3);
    if (y + 3 > s->y1) s->y1 = (int16_t)(y + 3);
  }
}

// Sky keys: top, horizon. Night, dawn, day, dusk.
const uint16_t kSky[4][2] PROGMEM = {{rgb565(8, 12, 34), rgb565(24, 32, 64)},
                                     {rgb565(58, 62, 120), rgb565(244, 150, 110)},
                                     {rgb565(60, 140, 224), rgb565(170, 216, 240)},
                                     {rgb565(76, 56, 120), rgb565(255, 136, 90)}};
// A bird in heading coordinates (forward, side): wings spread forward, then swept back.
const int8_t kBirdPts[2][6][2] PROGMEM = {{{1, 0}, {0, 0}, {0, -1}, {0, 1}, {1, -2}, {1, 2}}, {{1, 0}, {0, 0}, {-1, -1}, {-1, 1}, {-1, -2}, {-1, 2}}};
const uint8_t kSkyPal[6] PROGMEM = {0, 1, 2, 2, 3, 0};   // sky key at each of the six times below
constexpr uint16_t kStar = rgb565(230, 230, 255), kSun = rgb565(255, 240, 200), kMoon = rgb565(235, 235, 220),
                   kHills = rgb565(20, 28, 30), kSnow = rgb565(235, 240, 248), kBird = rgb565(18, 20, 30);

const BoidRules kRules PROGMEM = {20, 6, 2, 7, 2, 7, 12, 26, kBirdsW, 80, 10, 0, 0, 0};   // as fish.cpp's, in flash

// Epoch start: off one side, flying in. Later (the face entered mid-epoch): already in the sky.
void init(State* s, uint32_t e, uint32_t k) {
  bool left = e & 1;
  for (uint8_t i = 0; i < kBirdsN; i++) {
    uint32_t h = genHash(e * 104729 + i);
    int32_t x = k ? 20 + (int32_t)((h >> 24) % 80) : (left ? -8 - (int32_t)(h % 30) : kBirdsW + 8 + (int32_t)(h % 30));
    s->b[i].x = (int16_t)(x * 16);
    s->b[i].y = (int16_t)((15 + (int32_t)((h >> 8) % 40)) * 16);
    s->b[i].vx = (int16_t)(left ? 20 : -20);
    s->b[i].vy = (int16_t)((int32_t)((h >> 16) % 9) - 4);
  }
  s->x0 = 0; s->y0 = 0; s->x1 = kBirdsW - 1; s->y1 = kBirdsH - 1;
}

void step(State* s, uint32_t e, uint32_t k) {
  // A murmuration: strong matching and pull, the goal sweeping wide figure eights over the sky.
  BoidRules r = pgmGet(&kRules);
  r.tx = (int16_t)(60 + (46 * genSin(k * 3 + e * 70)) / 127);
  r.ty = (int16_t)(40 + (26 * genSin(k * 5 + 32)) / 127);
  if (k >= kBirdsLeave) { r.margin = -1; r.goal = 5; r.tx = (e & 1) ? -60 : kBirdsW + 60; r.ty = 10; }
  s->x0 = s->y0 = 32767; s->x1 = s->y1 = -32768;
  flockBox(s);
  boidsStep(s->b, kBirdsN, r, genHash(e * 17 + k));
  flockBox(s);
}

struct Sky { uint16_t top, hor; int32_t night; int32_t sunX, sunY; bool sun; };

// The theme (render.h): auto follows the time (before the clock is set, day); fixed dark is the night sky at
// midnight, fixed light the day sky at noon, whatever the time.
Sky skyAt(const Frame& f) {
  Sky s = {pgm_read_word(&kSky[2][0]), pgm_read_word(&kSky[2][1]), 0, 0, 0, false};
  uint8_t th = uiThemeSetting();
  if (!f.timeValid && th != kThemeDark && th != kThemeLight) return s;
  int16_t rise, set;
  sunTimes(f, &rise, &set);
  // Fixed: solar midnight or noon from rise and set (not a clock hour: before the clock is set there is no zone).
  int32_t noon = (rise + set) / 2;
  int32_t m = sunWrap(th == kThemeDark ? noon + 720 : th == kThemeLight ? noon : f.hh * 60 + f.mm, rise - 60);
  // Keys in minutes: night until rise - 60, dawn at rise, day from rise + 60 to set - 60, dusk at set, night from set + 60.
  int32_t keys[6] = {rise - 60, rise, rise + 60, set - 60, set, set + 60};
  uint8_t a = 0, b = 0;
  int32_t n = 0;
  if (m <= keys[0] || m >= keys[5]) { a = b = 0; }
  else for (uint8_t i = 0; i < 5; i++)
    if (m < keys[i + 1]) { a = pgm_read_byte(kSkyPal + i); b = pgm_read_byte(kSkyPal + i + 1); n = (m - keys[i]) * 256 / (keys[i + 1] - keys[i]); break; }
  s.top = genMix(pgm_read_word(&kSky[a][0]), pgm_read_word(&kSky[b][0]), n);
  s.hor = genMix(pgm_read_word(&kSky[a][1]), pgm_read_word(&kSky[b][1]), n);
  s.night = (a == 0 ? 256 - n : 0) + (b == 0 ? n : 0);
  if (m > rise - 20 && m < set + 20) {   // the sun on an arc from the left horizon to the right
    int32_t p = (m - rise + 20) * 256 / (set - rise + 40);
    s.sunX = 6 + p * 108 / 256; s.sunY = 92 - (genSin((uint32_t)p / 2) * 80) / 127; s.sun = true;
  } else {
    int32_t p = ((m - set + 1440) % 1440) * 256 / (1440 - (set - rise));
    s.sunX = 6 + p * 108 / 256; s.sunY = 92 - (genSin((uint32_t)p / 2) * 70) / 127;
  }
  return s;
}

// The range on the horizon (gen_kit.h genPeaks): snow above kSnowLine, lit from the left (slopes rising to the right),
// the snow taking the sky's colour and going dark at night.
constexpr int32_t kRidgeW = kBirdsW, kSnowLine = 101;
struct Ridge { int16_t y[kRidgeW]; uint16_t snow, shade, rock; };
uint16_t skyPixel(const Sky& s, const Ridge& r, int32_t lx, int32_t ly, uint32_t t) {
  if (ly >= r.y[lx]) {
    bool lit = r.y[lx < kRidgeW - 1 ? lx + 1 : lx] < r.y[lx > 0 ? lx - 1 : lx];
    if (ly < kSnowLine + (genNoise1(lx * 60, 78) * 4) / 255) return lit ? r.snow : r.shade;
    return lit ? r.rock : kHills;
  }
  uint16_t c = genMix(s.top, s.hor, ly * 256 / 100);
  int32_t dx = lx - s.sunX, dy = ly - s.sunY, d2 = dx * dx + dy * dy;
  if (d2 <= 12) return s.sun ? kSun : kMoon;
  if (s.sun && d2 < 200) c = genMix(c, kSun, (200 - d2) / 3);
  if (s.night > 0 && ly < 90) {
    uint32_t h = genHash2(lx, ly, 9);
    if ((h & 127) == 0 && ((h >> 8) + t / 4) % 23) c = genMix(c, kStar, s.night * (int32_t)(128 + ((h >> 16) & 127)) >> 8);
  }
  return c;
}

void drawBird(const Boid& b, uint8_t i, uint32_t t, Rect area, uint16_t* buf) {
  int32_t n = genNorm(b.vx, b.vy);
  if (n == 0) n = 1;
  int32_t c = b.vx * 256 / n, s = b.vy * 256 / n, cx = b.x >> 4, cy = b.y >> 4;
  int32_t flap = genSin(t * 70 + i * 41) > 0 ? 0 : 1;   // wings up, then down and back
  for (uint8_t p = 0; p < 6; p++) {
    int32_t u = (int8_t)pgm_read_byte(&kBirdPts[flap][p][0]), v = (int8_t)pgm_read_byte(&kBirdPts[flap][p][1]);
    int32_t x = cx + ((u * c - v * s + 128) >> 8), y = cy + ((u * s + v * c + 128) >> 8);
    if (x >= 0 && x < kBirdsW && y >= 0 && y < kBirdsH) genPut<2>(genBox(), area, buf, x, y, kBird);
  }
}

void birdsDraw(const Item& it, const Frame& f, uint16_t, Rect area, uint16_t* buf) {
  uint32_t t = f.ms / kBirdsTickMs;
  Sky s = skyAt(f);
  Ridge r;
  genPeaks(r.y, kRidgeW, 77, 112, 9, 23);
  uint16_t snow = genMix(genMix(kSnow, s.hor, 80), kHills, s.night * 3 / 4);
  r.snow = snow; r.shade = genMix(snow, kHills, 110); r.rock = genMix(kHills, s.hor, 40);
  genScaled<2>(genBox(), area, buf, [&s, &r, t](int32_t lx, int32_t ly) { return skyPixel(s, r, lx, ly, t); });
  const Boid* b = birdsFlock(it, f.ms);
  if (!b) return;
  for (uint8_t i = 0; i < kBirdsN; i++) drawBird(b[i], i, t, area, buf);
}

Rect birdsBox(const Item&) { return genBox(); }
// The sky changes with the minute and, at night, when the stars twinkle (every 4 ticks); else only where the flock
// flew this tick is drawn again (docs/reference/face-budget.ko.md). No block: the whole box, as drawn.
uint8_t birdsDirty(const Item& it, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  uint32_t a = prev.ms / kBirdsTickMs, b = cur.ms / kBirdsTickMs;
  if (a == b && prev.mm == cur.mm) return 0;
  GenHead* h = genSim<State>(it, cur.ms, kBirdsTickMs, kBirdsEpoch, init, step);
  Rect box = birdsBox(it);
  if (!h || prev.mm != cur.mm || prev.hh != cur.hh || prev.timeValid != cur.timeValid || (skyAt(cur).night > 0 && a / 4 != b / 4)) {
    *out = *span = box;
    return 1;
  }
  const State* s = genBody<State>(h);
  if (s->x0 > s->x1) return 0;
  Rect r = clipRect({(int16_t)(s->x0 * 2), (int16_t)(s->y0 * 2), (int16_t)((s->x1 - s->x0 + 1) * 2), (int16_t)((s->y1 - s->y0 + 1) * 2)}, box);
  if (r.w <= 0 || r.h <= 0) return 0;
  *out = *span = r;
  return 1;
}

}  // namespace

const Boid* birdsFlock(const Item& it, uint32_t ms) {
  GenHead* h = genSim<State>(it, ms, kBirdsTickMs, kBirdsEpoch, init, step);
  return h ? genBody<State>(h)->b : nullptr;
}

SMALLTV_COMPONENT(birds) = {"birds", kKeyT, kKeyT, kCompOnce | kCompBoxed | kCompState | kCompLightPic, (uint16_t)kBirdsTickMs, birdsBox, birdsDirty, birdsDraw, nullptr};
