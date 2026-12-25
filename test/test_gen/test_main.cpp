// Generated backgrounds (gen_kit.h; features fish, birds, ridges, lenia, sand, fire, aurora). A face entered at tick T
// and stepped N frames draws the same picture every time (the studio and the device run the same rules from the same
// entry), whatever the bands, whatever JSON was parsed meanwhile. The state block is the face's: taken on entry, given
// back on leaving, one step a frame at most.
#include <math.h>
#include <stdio.h>
#include <time.h>
#include <string.h>
#include <new>
#include <stdlib.h>
#include <unity.h>
#include "screen_file.h"
#include "gen_kit.h"
#include "crc32.h"
#include "json_pool.h"
#include "fish.h"
#include "birds.h"
#include "ridges.h"
#include "lenia.h"
#include "sand.h"
#include "fire.h"
#include "aurora.h"
#include "sun.h"
#include "ui_tokens.h"

void setUp() {}
void tearDown() {}

static const char* const kGens[] = {"fish", "birds", "ridges", "lenia", "sand", "fire", "aurora"};
static const uint32_t kTick[] = {kFishTickMs, kBirdsTickMs, kRidgesTickMs, kLeniaTickMs, kSandTickMs, kFireTickMs, kAuroraTickMs};
static constexpr uint32_t kT = 3779000;   // the entry: fish, birds, lenia cross an epoch seam within 40 ticks
static uint16_t full[240 * 240], band[kTilePx];

static Screen screenOf(const char* js) {
  Screen s;
  TEST_ASSERT_EQUAL_INT((int)ScrErr::Ok, (int)screenParse(js, (uint32_t)strlen(js), &s));
  return s;
}
static Screen genScreen(const char* t) {
  char js[96];
  snprintf(js, sizeof js, "{\"v\":1,\"bg\":\"#FF0000\",\"items\":[{\"t\":\"%s\"}]}", t);
  return screenOf(js);
}
static Frame frameAt(uint32_t ms) {
  Frame f = {}; f.ms = ms; f.timeValid = true; f.hh = 17; f.mm = 40; f.mon = 3; f.mday = 20; f.nowUtc = 1773996000;
  return f;
}
static void leave() {   // a face with no generator: the block goes back
  Screen e = screenOf("{\"v\":1,\"bg\":\"#000000\",\"items\":[]}");
  screenRender(e, frameAt(0), {0, 0, 1, 1}, band);
}
static void clobber() { jsonParse("[1,2,3]", 7); }   // a weather or flight poll: it no longer touches the state
static uint32_t frameCrc(const Screen& s, uint32_t ms, bool bands = true) {
  if (!bands) screenRender(s, frameAt(ms), {0, 0, 240, 240}, full);
  for (int16_t y = 0; bands && y < 240; y += kTileRows) {
    screenRender(s, frameAt(ms), {0, y, 240, kTileRows}, band);
    memcpy(&full[y * 240], band, sizeof band);
  }
  return crc32((const uint8_t*)full, sizeof full);
}
// Entered at t0, then n frames one tick apart: the last frame's CRC. A parse after frame `parseAt`.
static uint32_t run(const Screen& s, uint32_t t0, uint32_t tick, uint32_t n, bool bands = true, uint32_t parseAt = 0) {
  leave();
  uint32_t c = frameCrc(s, t0, bands);
  for (uint32_t i = 1; i <= n; i++) {
    c = frameCrc(s, t0 + i * tick, bands);
    if (i == parseAt) clobber();
  }
  return c;
}

// The same entry and the same frames give the same picture: twice, drawn whole or in bands, with a parse in the
// middle, drawn again at the same ms (no hidden step). And it moves.
void gen_progress_follows_the_entry() {
  for (uint8_t g = 0; g < 7; g++) {
    Screen s = genScreen(kGens[g]);
    uint32_t a = run(s, kT, kTick[g], 40);
    TEST_ASSERT_EQUAL_HEX32_MESSAGE(a, frameCrc(s, kT + 40 * kTick[g]), kGens[g]);
    TEST_ASSERT_TRUE_MESSAGE(frameCrc(s, kT + 41 * kTick[g]) != a, kGens[g]);
    TEST_ASSERT_EQUAL_HEX32_MESSAGE(a, run(s, kT, kTick[g], 40), kGens[g]);
    TEST_ASSERT_EQUAL_HEX32_MESSAGE(a, run(s, kT, kTick[g], 40, false), kGens[g]);
    TEST_ASSERT_EQUAL_HEX32_MESSAGE(a, run(s, kT, kTick[g], 40, true, 20), kGens[g]);
  }
}

// What the device does (normal.cpp displayLoop): the glass gets one full draw on entry, then only each frame's dirty
// rects in bands. Every component with a tick (the generators and the rest, e.g. jelly), by day and at night, over
// 800 ticks (sand 1300: it drains and pours again): the glass equals a full draw of the same frame (same ms: no step).
static uint16_t glass[240 * 240];
static void drawInto(uint16_t* dst, const Screen& s, const Frame& f, Rect r) {
  r = clipRect(r, {0, 0, 240, 240});
  for (int16_t y = r.y; y < r.y + r.h; y += kTileRows) {
    int16_t rows = r.y + r.h - y < kTileRows ? (int16_t)(r.y + r.h - y) : kTileRows;
    screenRender(s, f, {r.x, y, r.w, rows}, band);
    for (int16_t j = 0; j < rows; j++) memcpy(&dst[(y + j) * 240 + r.x], &band[j * r.w], (size_t)r.w * 2);
  }
}
void gen_dirty_rects_cover_every_change() {
  for (uint8_t c = 0; c < componentCount(); c++) {
    if (!componentTickMs(c) || pgmGet(componentPtr(c)).need != kKeyT) continue;
    char name[24];
    snprintf(name, sizeof name, "%s", pgmGet(componentPtr(c)).name);
    Screen s = genScreen(name);
    for (uint8_t th = kThemeDark; th <= kThemeLight; th++)
    for (uint8_t hh = 12; hh <= 23; hh += 11) {
      uiTheme(th);
      leave();
      Frame prev = frameAt(kT);
      prev.hh = hh;
      drawInto(glass, s, prev, {0, 0, 240, 240});
      const uint32_t ticks = strcmp(name, "sand") ? 800 : 1300;
      for (uint32_t i = 1; i <= ticks; i++) {
        Frame cur = prev;
        cur.ms = kT + i * componentTickMs(c);
        Rect r[8];
        uint8_t n = screenDirty(s, prev, cur, r, 8);
        for (uint8_t k = 0; k < n; k++) drawInto(glass, s, cur, r[k]);
        drawInto(full, s, cur, {0, 0, 240, 240});
        if (memcmp(glass, full, sizeof full)) {
          char m[64];
          snprintf(m, sizeof m, "%s theme %u %02u:00 tick %u", name, th, hh, (unsigned)i);
          TEST_FAIL_MESSAGE(m);
        }
        prev = cur;
      }
    }
  }
  uiTheme(kThemeNone);
}

// The load budget (docs/reference/face-budget.ko.md): busy % = kBaseBusy + (step + bands x (kBandUs + band) + px x (draw + kPushNs))
// / tick. px and bands: the mean dirty pixels and 16-row bands (drawArea's, each one displayPush and one screenRender) a
// tick, from screenDirty over 800 ticks, by day and at night, the larger frame. step, band and draw are each
// component's device costs, fitted to /api/diag busy_pct on 11-24 (the doc) or, for a new one, estimated before it is
// written (the doc's rule). band is what its draw does once a call whatever the area (birds: the ridge, the sky, the
// flock); kBandUs the panel window each band sets. Every component that ticks must be listed here, and its prediction
// stay within its cap: kBudget, or for a face already over it on 11-24, that day's measurement (not to get worse; to
// bring down).
struct Cost { const char* name; uint32_t stepUs, bandUs, drawNs; uint8_t cap; };
static const Cost kCosts[] = {
    {"aurora", 450, 0, 612, 50}, {"fire", 4900, 0, 343, 81}, {"sand", 700, 2, 188, 50}, {"birds", 710, 1050, 325, 50},
    {"fish", 760, 0, 534, 75}, {"jelly", 280, 0, 81, 50}, {"lenia", 14200, 0, 689, 64}, {"ridges", 400, 0, 1057, 50},
    {"companion", 200, 0, 1060, 50}, {"rail", 0, 600, 300, 50}, {"transit_map", 0, 600, 300, 50}, {"board", 0, 400, 300, 50}};
static constexpr uint32_t kPushNs = 690, kBandUs = 10, kBaseBusy = 4, kBudget = 50;
static const char* const kNoBudget[] = {"text"};   // needs keys: a strip as wide as its item, drawn only while it scrolls
void gen_face_budget() {
  for (const Cost& k : kCosts) TEST_ASSERT_TRUE_MESSAGE(k.cap >= kBudget, k.name);
  for (uint8_t c = 0; c < componentCount(); c++) {
    if (!componentTickMs(c)) continue;
    Component cp = pgmGet(componentPtr(c));
    char name[24];
    snprintf(name, sizeof name, "%s", cp.name);
    bool skip = false;
    for (const char* n : kNoBudget) skip |= !strcmp(n, name);
    if (skip) continue;
    const Cost* k = nullptr;
    for (const Cost& x : kCosts) if (!strcmp(x.name, name)) k = &x;
    TEST_ASSERT_NOT_NULL_MESSAGE(k, name);   // a new animated component: declare its cost (docs/reference/face-budget.ko.md)
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kKeyT, cp.need, name);
    Screen s = genScreen(name);
    uint64_t us = 0, px = 0, bands = 0;
    uint32_t at[2][2];   // busy by day, at night; dark theme, light theme (render.h: a light variant)
    for (uint8_t th = kThemeDark; th <= kThemeLight; th++)
    for (uint8_t hh = 12; hh <= 23; hh += 11) {
      uiTheme(th);
      leave();
      Frame prev = frameAt(kT);
      prev.hh = hh;
      screenRender(s, prev, {0, 0, 240, kTileRows}, band);
      uint64_t sumPx = 0, sumBands = 0;
      for (uint32_t i = 1; i <= 800; i++) {
        Frame cur = prev;
        cur.ms = kT + i * componentTickMs(c);
        Rect r[8];
        uint8_t n = screenDirty(s, prev, cur, r, 8);
        for (uint8_t j = 0; j < n; j++) { sumPx += (uint32_t)r[j].w * r[j].h; sumBands += (r[j].h + kTileRows - 1) / kTileRows; }
        screenRender(s, cur, {0, 0, 240, kTileRows}, band);   // a frame drawn: the simulation's step
        prev = cur;
      }
      uint64_t u = k->stepUs + (sumBands * (kBandUs + k->bandUs) + sumPx * (k->drawNs + kPushNs) / 1000) / 800;
      at[th - kThemeDark][hh > 12] = kBaseBusy + (uint32_t)u / (componentTickMs(c) * 10);
      if (u > us) { us = u; px = sumPx / 800; bands = sumBands * 10 / 800; }
    }
    uint32_t busy = kBaseBusy + (uint32_t)us / (componentTickMs(c) * 10);
    printf("budget %-9s tick %4u ms  px %6u  bands %2u.%u  frame %6u us  busy %3u %% (dark: day %u, night %u; light: day %u, night %u; cap %u)\n",
           name, componentTickMs(c), (unsigned)px, (unsigned)(bands / 10), (unsigned)(bands % 10), (unsigned)us, (unsigned)busy,
           (unsigned)at[0][0], (unsigned)at[0][1], (unsigned)at[1][0], (unsigned)at[1][1], k->cap);
    TEST_ASSERT_TRUE_MESSAGE(busy <= k->cap, name);
    TEST_ASSERT_TRUE_MESSAGE(us < componentTickMs(c) * 1000, name);   // a frame ends within its tick
  }
  uiTheme(kThemeNone);
}

// An odd area draws what the 16-row bands draw, and the background fills its box (no screen bg inside it).
void gen_band_split_and_box() {
  static uint16_t one[101 * 37];
  for (uint8_t g = 0; g < 7; g++) {
    Screen s = genScreen(kGens[g]);
    run(s, kT, kTick[g], 50);
    screenRender(s, frameAt(kT + 50 * kTick[g]), {71, 95, 101, 37}, one);
    for (int r = 0; r < 37; r++) TEST_ASSERT_EQUAL_INT_MESSAGE(0, memcmp(&one[r * 101], &full[(95 + r) * 240 + 71], 101 * 2), kGens[g]);
    Rect box = componentBox(s.items[0]);
    TEST_ASSERT_EQUAL_INT16(0, box.y);
    TEST_ASSERT_TRUE(box.h >= 224 && box.h <= kPaintH);
    int red = 0;
    for (int y = 0; y < box.h; y++)
      for (int x = 0; x < 240; x++) red += full[y * 240 + x] == 0xF800;
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, red, kGens[g]);
  }
}

// Two generators on one face: the first item has the block, the second draws its plain background.
void gen_second_on_a_face_draws_plain() {
  Screen both = screenOf("{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"fish\"},{\"t\":\"sand\"}]}");
  leave();
  frameCrc(both, 39900);
  frameCrc(both, 40000);
  TEST_ASSERT_NOT_NULL(fishSchool(both.items[0], 40000));
  TEST_ASSERT_NULL(sandCells(both.items[1], 40000));
  uint16_t c = full[0];   // the sand's plain background over its whole box
  for (int i = 0; i < 240 * kSandH * 4; i++) TEST_ASSERT_EQUAL_HEX16(c, full[i]);
}

// Fish entered at an epoch start: in from the side, gathered round the food while it sinks, all off the screen at the
// end. Entered mid-epoch: in the tank at once.
void fish_school_feeds_and_leaves() {
  Screen s = genScreen("fish");
  const Item& it = s.items[0];
  leave();
  frameCrc(s, 0);
  const Boid* b = nullptr;
  auto to = [&](uint32_t k) { for (uint32_t t = 1; t <= k; t++) b = fishSchool(it, t * kFishTickMs); };
  int in = 0;
  to(200);
  for (uint8_t i = 0; i < kFishN; i++) in += b[i].x >= 0 && b[i].x < kFishW * 16;
  TEST_ASSERT_TRUE(in >= kFishN * 2 / 3);
  uint32_t k = kFishFeedFrom + 200;
  for (uint32_t t = 201; t <= k; t++) b = fishSchool(it, t * kFishTickMs);
  int16_t fx, fy;
  fishFood(0, k, &fx, &fy);
  int near = 0;
  for (uint8_t i = 0; i < kFishN; i++) near += genNorm((b[i].x >> 4) - fx, (b[i].y >> 4) - fy) < 30;
  TEST_ASSERT_TRUE(near >= kFishN * 2 / 3);
  for (uint32_t t = k + 1; t <= kFishEpoch - 1; t++) b = fishSchool(it, t * kFishTickMs);
  for (uint8_t i = 0; i < kFishN; i++)
    TEST_ASSERT_TRUE(b[i].x < -4 * 16 || b[i].x > (kFishW + 4) * 16 || b[i].y < -4 * 16 || b[i].y > (kFishH + 4) * 16);
  leave();
  frameCrc(s, 1000 * kFishTickMs);
  b = fishSchool(it, 1000 * kFishTickMs);
  in = 0;
  for (uint8_t i = 0; i < kFishN; i++) in += b[i].x >= 0 && b[i].x < kFishW * 16;
  TEST_ASSERT_EQUAL_INT(kFishN, in);
}

// Birds' sun: 06:00 / 18:00 without a place; Seoul (37.57 N, 126.98 E, UTC+9) on 21 June rises about 05:11 and sets
// about 19:56, on 21 December 07:43 and 17:17 (KASI tables), within 15 minutes.
void birds_sun_follows_place_and_date() {
  Frame f = {}; f.mon = 6; f.mday = 21; f.hh = 12; f.mm = 0; f.nowUtc = 1782010800;   // 2026-06-21 03:00 UTC
  int16_t r, s;
  sunPlace(0, 0);
  sunTimes(f, &r, &s);
  TEST_ASSERT_EQUAL_INT16(360, r); TEST_ASSERT_EQUAL_INT16(1080, s);
  sunPlace(37570000, 126980000);
  sunTimes(f, &r, &s);
  TEST_ASSERT_INT_WITHIN(15, 5 * 60 + 11, r); TEST_ASSERT_INT_WITHIN(15, 19 * 60 + 56, s);
  f.mon = 12; f.nowUtc = 1797822000;   // 2026-12-21 03:00 UTC
  sunTimes(f, &r, &s);
  TEST_ASSERT_INT_WITHIN(15, 7 * 60 + 43, r); TEST_ASSERT_INT_WITHIN(15, 17 * 60 + 17, s);
  sunPlace(0, 0);
}

// Lenia: the Orbium set down on entry lives the whole epoch and glides. Every step its mass stays an Orbium's (no
// reseed: a new one would land elsewhere, so consecutive steps share most lit cells), and by the end it has left the
// cells it started on. Also prints the host time a step (the device estimate is x 45, ADR-0005).
static int leniaLit(const uint8_t* c, bool* lit) {
  int n = 0;
  for (int i = 0; i < kLeniaW * kLeniaH; i++) n += lit[i] = c[i] > 128;
  return n;
}
void lenia_orbium_lives_and_glides() {
  static bool first[kLeniaW * kLeniaH], prev[kLeniaW * kLeniaH], now[kLeniaW * kLeniaH];
  Screen ls = genScreen("lenia");
  leave();
  frameCrc(ls, 0);
  const uint8_t* c = leniaCells(ls.items[0], 0);
  leniaLit(c, first);
  memcpy(prev, first, sizeof prev);
  clock_t t0 = clock();
  for (uint32_t t = 1; t < kLeniaEpoch; t++) {
    c = leniaCells(ls.items[0], t * kLeniaTickMs);
    long mass = 0;
    for (int i = 0; i < kLeniaW * kLeniaH; i++) mass += c[i];
    TEST_ASSERT_TRUE(mass > 25 * 255 && mass < 45 * 255);
    int n = leniaLit(c, now), both = 0;
    for (int i = 0; i < kLeniaW * kLeniaH; i++) both += now[i] && prev[i];
    TEST_ASSERT_TRUE(n > 10 && both * 2 > n);
    memcpy(prev, now, sizeof prev);
  }
  double us = (double)(clock() - t0) * 1e6 / CLOCKS_PER_SEC / (kLeniaEpoch - 1);
  printf("lenia: %.0f us a step on the host, %.1f ms on the device (x 45, estimate)\n", us, us * 45 / 1000);
  int n = 0, stay = 0;
  for (int i = 0; i < kLeniaW * kLeniaH; i++) { n += first[i]; stay += first[i] && prev[i]; }
  TEST_ASSERT_TRUE(stay * 4 < n);
}

// Lenia's view follows the creature: through a whole epoch (and the next one's new Orbium) its centre, the torus
// circular mean worked out here in floating point, is drawn within 2 cells of (120, kLeniaEyeY).
static double leniaMean(const uint8_t* c, bool xAxis) {
  int n = xAxis ? kLeniaW : kLeniaH;
  double sn = 0, cs = 0;
  for (int i = 0; i < kLeniaW * kLeniaH; i++) {
    double a = 2 * M_PI * (xAxis ? i % kLeniaW : i / kLeniaW) / n;
    sn += c[i] * sin(a); cs += c[i] * cos(a);
  }
  return fmod(atan2(sn, cs) / (2 * M_PI) * n + n, n);
}
void lenia_view_follows_the_creature() {
  Screen ls = genScreen("lenia");
  leave();
  frameCrc(ls, 0);
  int32_t cam[2];
  double worst = 0;
  for (uint32_t t = 0; t < kLeniaEpoch + 100; t++) {
    const uint8_t* c = leniaCells(ls.items[0], t * kLeniaTickMs, cam);
    for (int a = 0; a < 2; a++) {
      int n = a ? kLeniaH : kLeniaW;
      double d = fmod(leniaMean(c, a == 0) - cam[a] / 256.0 + 1.5 * n, n) - 0.5 * n;   // cells off the camera
      worst = fmax(worst, fabs(d));
    }
  }
  printf("lenia: the centre at most %.2f cells from the view's centre\n", worst);
  TEST_ASSERT_TRUE(worst < 2);
}

// Sand only gains grains while it pours and is empty after the drain.
void sand_pours_then_drains() {
  Screen ss = genScreen("sand");
  leave();
  frameCrc(ss, 0);
  const uint8_t* g = nullptr;
  int last = 0;
  for (uint32_t t = 1; t < kSandCycle; t++) {
    g = sandCells(ss.items[0], t * kSandTickMs);
    if (t % 100 || t >= kSandDrain - 60) continue;
    int n = 0;
    for (int i = 0; i < kSandW * kSandH; i++) n += g[i] != 0;
    TEST_ASSERT_TRUE(n > last);
    last = n;
  }
  for (int i = 0; i < kSandW * kSandH; i++) TEST_ASSERT_EQUAL_UINT8(0, g[i]);
}

// Each layer falls as a shower, not a thin stream: once it reaches 24 rows down, the air there holds its grains at least
// 12 cells (48 px) apart.
void sand_falls_as_a_shower() {
  Screen ss = genScreen("sand");
  leave();
  frameCrc(ss, 0);
  int narrow = kSandW;
  for (uint32_t t = 1; t <= 200; t++) {
    const uint8_t* g = sandCells(ss.items[0], t * kSandTickMs);
    if (t < 60) continue;
    for (int l = 0; l < 3; l++) {
      int x0 = kSandW, x1 = -1;
      for (int i = 0; i < kSandW * 24; i++)
        if (g[i] >> (l * 2) & 3) { if (i % kSandW < x0) x0 = i % kSandW; if (i % kSandW > x1) x1 = i % kSandW; }
      if (x1 - x0 < narrow) narrow = x1 - x0;
    }
  }
  printf("sand: a layer's shower at least %d cells wide\n", narrow + 1);
  TEST_ASSERT_GREATER_OR_EQUAL_INT(12, narrow);
}

// A cell shows its nearest grain, whatever lies behind it, in the colours of its pour: two pours of other palettes differ.
void sand_shows_the_nearest_grain_in_its_palette() {
  Screen ss = genScreen("sand");
  uint16_t of[2][3][4] = {};
  TEST_ASSERT_NOT_EQUAL_UINT8(sandPalette(0), sandPalette(30000));
  for (uint32_t p = 0; p < 2; p++) {
    leave();
    for (uint32_t t = 0; t <= 600; t++) frameCrc(ss, p * 30000 + t * kSandTickMs, false);
    const uint8_t* g = sandCells(ss.items[0], p * 30000 + 600 * kSandTickMs);
    for (int i = 0; i < kSandW * kSandH; i++) {
      int l = 2;
      while (l >= 0 && !(g[i] >> (l * 2) & 3)) l--;
      if (l < 0) continue;
      uint16_t& c = of[p][l][g[i] >> (l * 2) & 3];
      uint16_t px = full[i / kSandW * 4 * 240 + i % kSandW * 4];
      if (!c) c = px;
      TEST_ASSERT_EQUAL_HEX16(c, px);
    }
  }
  for (int l = 0; l < 3; l++) TEST_ASSERT_NOT_EQUAL(of[0][l][1], of[1][l][1]);
}

// Whenever the face comes up (the rotation is a multiple of 30 s), it pours from the start: 25 s in there is a pile.
void sand_pours_on_every_entry() {
  Screen ss = genScreen("sand");
  for (uint32_t at = 0; at < 1200; at += 100) {
    leave();
    frameCrc(ss, at * kSandTickMs);
    const uint8_t* g = nullptr;
    for (uint32_t t = 1; t <= 250; t++) g = sandCells(ss.items[0], (at + t) * kSandTickMs);
    int n = 0;
    for (int i = kSandW * (kSandH - 6); i < kSandW * kSandH; i++) n += g[i] != 0;
    TEST_ASSERT_GREATER_THAN_INT(150, n);
  }
}

// The colours come from the time: whatever the turn (1..14 faces, 30 s to 30 min each), 17 visits show every palette and
// repeat the last one at most twice.
void sand_palette_never_locks() {
  static const uint32_t kSlots[] = {1, 2, 10, 20, 60};
  for (uint32_t faces = 1; faces <= 14; faces++)
    for (uint32_t r : kSlots) {
      uint32_t seen = 0;
      int same = 0;
      for (uint32_t v = 0; v < 17; v++) {
        uint8_t p = sandPalette(v * faces * r * 30000);
        TEST_ASSERT_LESS_THAN_UINT8(kSandPalettes, p);
        seen |= 1U << p;
        same += p == sandPalette((v + 1) * faces * r * 30000);
      }
      TEST_ASSERT_EQUAL_HEX32((1U << kSandPalettes) - 1, seen);
      TEST_ASSERT_LESS_OR_EQUAL_INT(2, same);
    }
}

// Three layers: when the pour ends the far pile stands above the middle one, and that above the near one.
void sand_layers_stand_behind_each_other() {
  Screen ss = genScreen("sand");
  leave();
  frameCrc(ss, 0);
  const uint8_t* g = nullptr;
  for (uint32_t t = 1; t < kSandDrain; t++) g = sandCells(ss.items[0], t * kSandTickMs);
  int n[3] = {0, 0, 0};
  for (int i = 0; i < kSandW * kSandH; i++)
    for (int l = 0; l < 3; l++) n[l] += (g[i] >> (l * 2) & 3) != 0;
  TEST_ASSERT_GREATER_THAN_INT(n[1] * 5 / 4, n[0]);
  TEST_ASSERT_GREATER_THAN_INT(n[2] * 5 / 4, n[1]);
  TEST_ASSERT_LESS_THAN_INT(kSandW * kSandH * 3 / 4, n[0]);   // the sky is not full
}

// A grain is a flat 4 x 4 px square: nothing blurs into the background round it.
void sand_grains_are_sharp() {
  Screen ss = genScreen("sand");
  leave();
  for (uint32_t t = 0; t <= 100; t++) frameCrc(ss, t * kSandTickMs, false);
  for (int y = 0; y < kSandH * 4; y++)
    for (int x = 0; x < 240; x++) TEST_ASSERT_EQUAL_HEX16(full[(y & ~3) * 240 + (x & ~3)], full[y * 240 + x]);
}

// Ridges: the plan never fills its table (nothing on the screen is dropped), and over an hour of scrolling it puts
// up mountains, flat hills, boats, trees, houses and a pagoda (shan-shui-inf's planner and vegetate rules).
void ridges_plan_fits_and_grows() {
  alignas(8) static uint8_t block[kGenStateMax];
  uint32_t most = 0, sum[6] = {};
  for (uint32_t t = 0; t < 36000; t += 3) {
      RidgesCount c = ridgesCount((t & 1 ? 2000000000u / kRidgesTickMs : 0) + t / 2, block);   // near 0 and 23 days on
      uint32_t n = c.mount + c.flat + c.boat;
      if (n > most) most = n;
      sum[0] += c.mount; sum[1] += c.flat; sum[2] += c.boat; sum[3] += c.tree; sum[4] += c.house; sum[5] += c.pagoda;
      if (c.mount) TEST_ASSERT_TRUE(c.tree > 0);
    }
  printf("ridges: at most %lu objects; mount %lu flat %lu boat %lu tree %lu house %lu pagoda %lu (plan-ticks)\n",
         (unsigned long)most, (unsigned long)sum[0], (unsigned long)sum[1], (unsigned long)sum[2], (unsigned long)sum[3],
         (unsigned long)sum[4], (unsigned long)sum[5]);
  TEST_ASSERT_TRUE(most < 10);   // ridges.cpp kObj: a full table could have dropped one
  for (uint32_t k = 0; k < 6; k++) TEST_ASSERT_TRUE(sum[k] > 0);
}

// Switches (the device stalled 1958 ms on one, 11-20: the old state stepped from the epoch start). Ten switches 50 ms
// apart round the stateful backgrounds, then 30 frames of each, a frame late by 10 ticks among them. Work a frame,
// on a virtual clock: steps (an entry's init counts as one) x kCostUs, the device's time per step (estimate: host
// x 45, ADR-0005 11-21 record). At most one step a frame; every block taken is given back; nothing else allocated.
static uint32_t g_takes, g_gives, g_live, g_news;
static bool g_fail;
static void* take(uint32_t n) { if (g_fail) return nullptr; g_takes++; g_live++; return malloc(n); }
static void give(void* p) { g_gives++; g_live--; free(p); }
void* operator new(size_t n) { g_news++; void* p = malloc(n); if (!p) abort(); return p; }
void operator delete(void* p) noexcept { free(p); }
void operator delete(void* p, size_t) noexcept { free(p); }

static const char* const kSim[] = {"fish", "birds", "lenia", "sand", "fire"};
static const uint32_t kSimTick[] = {kFishTickMs, kBirdsTickMs, kLeniaTickMs, kSandTickMs, kFireTickMs};
static const uint32_t kSimEpoch[] = {kFishEpoch, kBirdsEpoch, kLeniaEpoch, 0xFFFFFFFFU, 0xFFFFFFFFU};
static const uint32_t kCostUs[] = {120, 540, 8800, 1150, 8300};   // device us per step (estimate; lenia: host 196 us x 45, 11-23)
static uint32_t g_worstUs;
// One frame; its steps from the state before and after (an epoch seam is one step: init of the next).
static uint32_t frameSteps(uint8_t g, const Screen& s, uint32_t ms) {
  GenSlot& slot = genSlot();
  bool had = slot.p && slot.comp == s.items[0].t && ((GenHead*)slot.p)->ready;
  GenHead before = had ? *(GenHead*)slot.p : GenHead{0, 0, 0, 0};
  frameCrc(s, ms);
  TEST_ASSERT_NOT_NULL_MESSAGE(slot.p, kSim[g]);
  const GenHead& after = *(GenHead*)slot.p;
  uint32_t steps = had ? (after.e - before.e) * kSimEpoch[g] + after.k - before.k : 1;
  uint32_t us = steps * kCostUs[g];
  if (us > g_worstUs) g_worstUs = us;
  return steps;
}
void gen_switches_take_and_give_one_block() {
  leave();   // the default block is not the hooks'
  genMem() = {take, give};
  uint32_t news = g_news;
  g_worstUs = 0;
  for (uint32_t i = 0; i < 10; i++) {
    uint8_t g = (uint8_t)(i % 5);
    TEST_ASSERT_EQUAL_UINT32(1, frameSteps(g, genScreen(kSim[g]), kT + i * 50));
    TEST_ASSERT_EQUAL_UINT32(i + 1, g_takes);
    TEST_ASSERT_EQUAL_UINT32(1, g_live);
  }
  for (uint8_t g = 0; g < 5; g++) {
    Screen s = genScreen(kSim[g]);
    uint32_t ms = kT + 7 * kSimTick[g];
    frameSteps(g, s, ms);
    for (uint32_t j = 0; j < 30; j++) {
      ms += (j == 15 ? 10 : 1) * kSimTick[g];   // one frame 10 ticks late: still one step
      TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, frameSteps(g, s, ms), kSim[g]);
      TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, frameSteps(g, s, ms), kSim[g]);   // the same frame again: none
    }
  }
  leave();
  TEST_ASSERT_EQUAL_UINT32(0, g_live);
  TEST_ASSERT_EQUAL_UINT32(g_takes, g_gives);
  TEST_ASSERT_EQUAL_UINT32(news, g_news);
  TEST_ASSERT_TRUE(g_worstUs <= 8800);   // one step of the dearest (lenia)
  printf("switches: %lu blocks taken, %lu given back, worst frame %lu.%lu ms (one step)\n", (unsigned long)g_takes,
         (unsigned long)g_gives, (unsigned long)(g_worstUs / 1000), (unsigned long)(g_worstUs % 1000 / 100));
  // No memory: the plain background (fish: water and bubbles, no school), counted.
  g_fail = true;
  uint16_t before = genNoMem();
  Screen s = genScreen("fish");
  frameCrc(s, kT);
  TEST_ASSERT_NULL(fishSchool(s.items[0], kT));
  TEST_ASSERT_EQUAL_UINT16(before + 1, genNoMem());
  frameCrc(s, kT + kFishTickMs);
  TEST_ASSERT_EQUAL_UINT16(before + 1, genNoMem());   // once per entry, not per frame
  leave();
  g_fail = false;
  TEST_ASSERT_EQUAL_UINT32(g_takes, g_gives);
  genMem() = {nullptr, nullptr};
}

// The theme (render.h) on the pictures: birds' sky fixed dark is the night of midnight at noon, fixed light the day at
// midnight, auto the time; fish and sand have a light picture that differs from the dark one, and a clock over them
// then draws in the light fg; the night-only faces (aurora, fire, jelly, lenia) and ridges' paper stay as they are.
static uint32_t themed(const char* js, uint8_t theme, uint8_t hh) {
  Screen s = screenOf(js);
  uiTheme(theme);
  leave();
  Frame f = frameAt(kT);
  f.hh = hh; f.mm = 0;
  drawInto(full, s, f, {0, 0, 240, 240});
  uiTheme(kThemeNone);
  return crc32((const uint8_t*)full, sizeof full);
}
static uint32_t inkOf(uint16_t c) { uint32_t n = 0; for (int i = 0; i < 240 * 240; i++) n += full[i] == c; return n; }
void theme_on_the_pictures() {
  // Fixed dark before the clock is set (nowUtc 0, so no zone), a place far east: still the night sky, no sun; fixed light:
  // the day sky. Row 0 is the sky's top colour but for a star: night (8, 12, 34), day (60, 140, 224).
  {
    const char* bj = "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"birds\"}]}";
    Screen bs = screenOf(bj);
    static const int32_t kLons[] = {127000000, 170000000};
    for (int32_t lon : kLons) {
      sunPlace(37000000, lon);
      for (uint8_t th = kThemeDark; th <= kThemeLight; th++) {
        uiTheme(th);
        leave();
        Frame f = frameAt(kT); f.timeValid = false; f.nowUtc = 0; f.hh = f.mm = 0; f.mon = 3; f.mday = 20;
        drawInto(full, bs, f, {0, 0, 240, 240});
        uint16_t top = th == kThemeDark ? rgb565(8, 12, 34) : rgb565(60, 140, 224);
        int n = 0;
        for (int x = 0; x < 240; x++) n += full[x] == top;
        char m[48]; snprintf(m, sizeof m, "lon %d theme %u", (int)(lon / 1000000), th);
        TEST_ASSERT_TRUE_MESSAGE(n > 200, m);
      }
    }
    uiTheme(kThemeNone);
    sunPlace(0, 0);
  }
  const char* birds = "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"birds\"}]}";
  TEST_ASSERT_EQUAL_HEX32(themed(birds, kThemeAuto, 0), themed(birds, kThemeDark, 12));     // night at noon
  TEST_ASSERT_EQUAL_HEX32(themed(birds, kThemeAuto, 12), themed(birds, kThemeLight, 0));    // day at midnight
  TEST_ASSERT_TRUE(themed(birds, kThemeAuto, 12) != themed(birds, kThemeAuto, 0));
  TEST_ASSERT_EQUAL_HEX32(themed(birds, kThemeNone, 12), themed(birds, kThemeAuto, 12));    // auto: as before themes
  static const char* const kLightPics[] = {"fish", "sand"};
  for (const char* g : kLightPics) {
    char js[160];
    snprintf(js, sizeof js, "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"%s\"},{\"t\":\"clock\",\"x\":30,\"y\":20,\"c\":\"#E8F8FF\",\"size\":76}]}", g);
    uint32_t dark = themed(js, kThemeDark, 12), light = themed(js, kThemeLight, 12);
    TEST_ASSERT_TRUE_MESSAGE(dark != light, g);
    TEST_ASSERT_TRUE_MESSAGE(inkOf(kUiLightFg) > 500 && inkOf(rgb565(232, 248, 255)) == 0, g);   // the clock in the light fg
    TEST_ASSERT_EQUAL_HEX32_MESSAGE(themed(js, kThemeAuto, 12), light, g);
    TEST_ASSERT_EQUAL_HEX32_MESSAGE(themed(js, kThemeAuto, 0), themed(js, kThemeDark, 0), g);   // the clock reads 00:00
  }
  static const char* const kSame[] = {"aurora", "fire", "jelly", "lenia", "ridges"};
  for (const char* g : kSame) {
    char js[96];
    snprintf(js, sizeof js, "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"%s\"}]}", g);
    TEST_ASSERT_EQUAL_HEX32_MESSAGE(themed(js, kThemeDark, 12), themed(js, kThemeLight, 12), g);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(gen_progress_follows_the_entry);
  RUN_TEST(gen_band_split_and_box);
  RUN_TEST(gen_dirty_rects_cover_every_change);
  RUN_TEST(gen_face_budget);
  RUN_TEST(gen_second_on_a_face_draws_plain);
  RUN_TEST(fish_school_feeds_and_leaves);
  RUN_TEST(birds_sun_follows_place_and_date);
  RUN_TEST(theme_on_the_pictures);
  RUN_TEST(lenia_orbium_lives_and_glides);
  RUN_TEST(lenia_view_follows_the_creature);
  RUN_TEST(sand_pours_then_drains);
  RUN_TEST(sand_falls_as_a_shower);
  RUN_TEST(sand_pours_on_every_entry);
  RUN_TEST(sand_grains_are_sharp);
  RUN_TEST(sand_shows_the_nearest_grain_in_its_palette);
  RUN_TEST(sand_palette_never_locks);
  RUN_TEST(sand_layers_stand_behind_each_other);
  RUN_TEST(ridges_plan_fits_and_grows);
  RUN_TEST(gen_switches_take_and_give_one_block);
  return UNITY_END();
}
