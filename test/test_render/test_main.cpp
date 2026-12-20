#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "render.h"
#include "companion.h"
#include "jelly.h"
#include "crc32.h"
#include "screen_file.h"
#include "face_rotate.h"
#include "ui_tokens.h"
#include "sun.h"

void setUp() {}
void tearDown() {}

static const int16_t kClockW = 4 * kFontClock88.cell + kFontClock88.g[10].w;

// Black, white clock, grey rule below (a rect item next to a component).
static Screen clockScreen() {
  Screen s = {};
  s.bg = 0x0000; s.n = 2;
  s.items[0] = {componentFind("clock"), 0, 0, 76, kClockW, kFontClock88.h, 0xFFFF, false};
  s.items[1] = {componentFind("rect"), 0, 0, 200, 240, 4, 0x3186, false};
  return s;
}

static uint16_t full[240 * 240];
static uint16_t band[kTilePx];

// Renders area in kTileRows-high bands into a 240x240 frame.
static void renderBands(const Screen& s, const Frame& f, Rect area, uint16_t* frame) {
  for (int16_t y = area.y; y < area.y + area.h; y += kTileRows) {
    int16_t h = (area.y + area.h - y) < kTileRows ? (int16_t)(area.y + area.h - y) : kTileRows;
    Rect b = {area.x, y, area.w, h};
    screenRender(s, f, b, band);
    for (int16_t r = 0; r < h; r++) memcpy(&frame[(y + r) * 240 + area.x], &band[r * area.w], area.w * 2);
  }
}

static uint32_t frameCrc(const Screen& s, const Frame& f, const char* name) {
  renderBands(s, f, {0, 0, 240, 240}, full);
  const char* dir = getenv("GOLDEN_PNG");
  if (dir) {   // PPM for a person to look at; no image library needed
    char path[512]; snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE* fp = fopen(path, "wb");
    if (fp) {
      fprintf(fp, "P6 240 240 255\n");
      for (int i = 0; i < 240 * 240; i++) {
        uint16_t p = full[i];
        uint8_t rgb[3] = {(uint8_t)((p >> 11) << 3), (uint8_t)(((p >> 5) & 63) << 2), (uint8_t)((p & 31) << 3)};
        fwrite(rgb, 1, 3, fp);
      }
      fclose(fp);
    }
  }
  uint32_t c = crc32((const uint8_t*)full, sizeof full);
  printf("%s crc32=0x%08X\n", name, (unsigned)c);
  return c;
}

void cells_fixed_width() {
  Item it = {componentFind("clock"), 0, 10, 20, kClockW, kFontClock88.h, 0xFFFF, false};
  Rect c[5];
  TEST_ASSERT_EQUAL_UINT8(5, clockCells(it, c));
  TEST_ASSERT_EQUAL_INT16(10, c[0].x);
  int sum = 0;
  for (int i = 0; i < 5; i++) {
    if (i != 2) TEST_ASSERT_EQUAL_INT16(kFontClock88.cell, c[i].w);
    TEST_ASSERT_EQUAL_INT16(20, c[i].y); TEST_ASSERT_EQUAL_INT16(kFontClock88.h, c[i].h);
    if (i > 0) TEST_ASSERT_EQUAL_INT16(c[i - 1].x + c[i - 1].w, c[i].x);   // adjacent, no overlap
    sum += c[i].w;
  }
  TEST_ASSERT_EQUAL_INT(it.w, sum);
  TEST_ASSERT_TRUE(it.w <= 240);
}

static uint8_t dirty(Frame a, Frame b, Rect* out, uint8_t max = 8) {
  Screen s = clockScreen();
  return screenDirty(s, a, b, out, max);
}

static void assertRect(Rect e, Rect a) {
  TEST_ASSERT_EQUAL_INT16(e.x, a.x); TEST_ASSERT_EQUAL_INT16(e.y, a.y);
  TEST_ASSERT_EQUAL_INT16(e.w, a.w); TEST_ASSERT_EQUAL_INT16(e.h, a.h);
}

void dirty_one_digit() {
  Rect c[5], o[8];
  clockCells(clockScreen().items[0], c);
  TEST_ASSERT_EQUAL_UINT8(1, dirty({true, 12, 34}, {true, 12, 35}, o));
  assertRect(c[4], o[0]);
}

void dirty_rollover() {
  Rect c[5], o[8];
  clockCells(clockScreen().items[0], c);
  TEST_ASSERT_EQUAL_UINT8(3, dirty({true, 12, 59}, {true, 13, 0}, o));
  assertRect(c[1], o[0]); assertRect(c[3], o[1]); assertRect(c[4], o[2]);
}

void dirty_sync_all_cells() {
  Rect o[8];
  // --:-- -> 09:05: all five cells, colon included
  TEST_ASSERT_EQUAL_UINT8(5, dirty({false, 0, 0}, {true, 9, 5}, o));
}

void dirty_none_same_minute() {
  Rect o[8];
  TEST_ASSERT_EQUAL_UINT8(0, dirty({true, 7, 7}, {true, 7, 7}, o));
  TEST_ASSERT_EQUAL_UINT8(0, dirty({false, 1, 2}, {false, 3, 4}, o));
}

void dirty_respects_max() {
  Rect o[2];
  Item it = clockScreen().items[0];
  TEST_ASSERT_EQUAL_UINT8(1, dirty({true, 12, 59}, {true, 13, 0}, o, 2));
  assertRect({it.x, it.y, it.w, it.h}, o[0]);
}

void dirty_h12_leading_blank() {
  Screen s = clockScreen(); s.items[0].h12 = true;
  Rect o[8];
  // 12:59 -> 13:00 in 12-hour: "12:59" -> " 1:00", every digit cell changes
  TEST_ASSERT_EQUAL_UINT8(4, screenDirty(s, {true, 12, 59}, {true, 13, 0}, o, 8));
  // 00:00 shows as 12:00, same as 12:00
  TEST_ASSERT_EQUAL_UINT8(0, screenDirty(s, {true, 0, 0}, {true, 12, 0}, o, 8));
}

void render_rect_fill() {
  Screen s = {}; s.bg = 0x001F; s.n = 1;
  s.items[0] = {componentFind("rect"), 0, 10, 10, 50, 30, 0xF800, false};
  static uint16_t buf[50 * 30];
  screenRender(s, {false, 0, 0}, {10, 10, 50, 30}, buf);
  for (int i = 0; i < 50 * 30; i++) TEST_ASSERT_EQUAL_HEX16(0xF800, buf[i]);
  screenRender(s, {false, 0, 0}, {0, 0, 10, 10}, buf);   // outside the rect: bg only
  for (int i = 0; i < 100; i++) TEST_ASSERT_EQUAL_HEX16(0x001F, buf[i]);
}

// Pinned after looking at the frames (GOLDEN_PNG=dir pio test -e native -f test_render).
// Repinned for the 6x clock font based on DOSGothic (1bpp, square pixels): the digits changed, the rule did not.
static const uint32_t kGoldenDashes = 0x4412E958u;   // T3: --:-- in the faint grey
static const uint32_t kGolden1234 = 0x5BAC6F68u;
static const uint32_t kGoldenLayoutBands = 0x8764B7CEu;   // test/data/layout_bands.json at 13:05 (slots end at kSafeH)

void render_unsynced_dashes() {
  TEST_ASSERT_EQUAL_HEX32(kGoldenDashes, frameCrc(clockScreen(), {false, 0, 0}, "dashes"));
}

void render_golden_1234() {
  TEST_ASSERT_EQUAL_HEX32(kGolden1234, frameCrc(clockScreen(), {true, 12, 34}, "1234"));
}

// Partial updates must equal a full render after every step, not just at the end: a missed
// redraw that a later minute repairs (09:59 -> 10:00 showing 19:00 for an hour) fails here.
// item: the clock's h12 byte; sys: Frame.h12 (the system setting, read when the item inherits).
static void partialEqualsFull(uint8_t item, bool sys = false) {
  static uint16_t step[240 * 240], whole[240 * 240];
  Screen s = clockScreen(); s.items[0].h12 = item;
  Frame prev = {false, 0, 0}; prev.h12 = sys;
  renderBands(s, prev, {0, 0, 240, 240}, step);
  for (int m = 0; m < 1440; m++) {   // m == 0 is the sync step --:-- -> 00:00
    Frame cur = {true, (uint8_t)(m / 60), (uint8_t)(m % 60)}; cur.h12 = sys;
    Rect o[8];
    uint8_t n = screenDirty(s, prev, cur, o, 8);
    for (uint8_t i = 0; i < n; i++) renderBands(s, cur, o[i], step);
    renderBands(s, cur, {0, 0, 240, 240}, whole);
    if (memcmp(step, whole, sizeof step) != 0) {
      char msg[48]; snprintf(msg, sizeof msg, "h12=%d sys=%d at %02d:%02d", item, sys, m / 60, m % 60);
      TEST_FAIL_MESSAGE(msg);
    }
    prev = cur;
  }
}

void partial_equals_full_day() { partialEqualsFull(kH12Off); }
void partial_equals_full_day_h12() { partialEqualsFull(kH12On); }
void partial_equals_full_day_inherit() { partialEqualsFull(kH12Inherit, true); }

// An inheriting clock follows Frame.h12; an item's own h12 wins over it.
void h12_inherit_follows_system_item_wins() {
  static uint16_t a[240 * 240], b[240 * 240];
  Screen s = clockScreen();
  Frame f12 = {true, 13, 5}; f12.h12 = true;
  Frame f24 = {true, 13, 5};
  s.items[0].h12 = kH12On; renderBands(s, f24, {0, 0, 240, 240}, a);
  s.items[0].h12 = kH12Inherit; renderBands(s, f12, {0, 0, 240, 240}, b);
  TEST_ASSERT_EQUAL_MEMORY(a, b, sizeof a);   // inherit + system 12h = 12h
  s.items[0].h12 = kH12Off; renderBands(s, f24, {0, 0, 240, 240}, a);
  s.items[0].h12 = kH12Inherit; renderBands(s, f24, {0, 0, 240, 240}, b);
  TEST_ASSERT_EQUAL_MEMORY(a, b, sizeof a);   // inherit + system 24h = 24h
  s.items[0].h12 = kH12Off; renderBands(s, f12, {0, 0, 240, 240}, b);
  TEST_ASSERT_EQUAL_MEMORY(a, b, sizeof a);   // item off wins over system 12h
  s.items[0].h12 = kH12On; renderBands(s, f12, {0, 0, 240, 240}, b);
  TEST_ASSERT_TRUE(memcmp(a, b, sizeof a) != 0);   // and 13:05 vs 1:05 do differ
  // Only the system setting changing (settings saved) redraws an inheriting clock.
  Rect o[8];
  s.items[0].h12 = kH12Inherit;
  TEST_ASSERT_TRUE(screenDirty(s, f24, f12, o, 8) > 0);
  s.items[0].h12 = kH12Off;
  TEST_ASSERT_EQUAL_UINT8(0, screenDirty(s, f24, f12, o, 8));
}

void band_split_matches() {
  static uint16_t one[240 * 100];
  static uint16_t split[240 * 240];
  Screen s = clockScreen();
  Rect area = {0, 70, 240, 100};
  screenRender(s, {true, 8, 47}, area, one);
  renderBands(s, {true, 8, 47}, area, split);
  for (int r = 0; r < 100; r++)
    TEST_ASSERT_EQUAL_INT(0, memcmp(&one[r * 240], &split[(70 + r) * 240], 240 * 2));
}

// Companion after a red rect under the sprite's top-left corner; at tick 0 it stands at (0, kCompanionMaxY).
static Screen companionScreen() {
  Screen s = {};
  s.bg = 0x001F; s.n = 2;
  s.items[0] = {componentFind("rect"), 0, 0, kCompanionMaxY, 10, 10, 0xF800, false};
  s.items[1] = {componentFind("companion"), 0, 0, kCompanionMaxY, kCompanionPx, kCompanionPx, 0, false};
  return s;
}

// Pose 0 pixels: a transparent corner keeps the red rect and bg under it; body and line colour are drawn solid.
void render_companion_transparent_and_solid() {
  Screen s = companionScreen();
  Frame f = {};
  renderBands(s, f, {0, 0, 240, 240}, full);
  TEST_ASSERT_EQUAL_HEX16(0xF800, full[(kCompanionMaxY + 1) * 240 + 1]);   // rect under the box: row 1 col 1 is transparent
  TEST_ASSERT_EQUAL_HEX16(0x001F, full[0]);
  int body = 0, black = 0;
  for (int y = kCompanionMaxY; y < kCompanionMaxY + kCompanionPx; y++)
    for (int x = 0; x < kCompanionPx; x++) {
      uint16_t p = full[y * 240 + x];
      if (p == 0xF508) body++;   // #F0A040 as RGB565
      else if (p == 0x3AD5) black++;   // outline and screen: #3C5AA8, not black, so it shows on the black bg
      else TEST_ASSERT_TRUE(p == 0x001F || p == 0xF800);   // no other colour: transparent shows what is under
    }
  TEST_ASSERT_TRUE(body > 150 && black > 150);   // pose 0 has 198 body and 304 line pixels
  f.ms = 194 * kCompanionTickMs;   // hover pose, 2 steps along: another picture
  static uint16_t other[240 * 240];
  renderBands(s, f, {0, 0, 240, 240}, other);
  TEST_ASSERT_TRUE(memcmp(full, other, sizeof full) != 0);
}

void render_companion_band_split() {
  static uint16_t one[240 * 100], split[240 * 240];
  Screen s = companionScreen();
  Frame f = {}; f.ms = 196 * kCompanionTickMs;
  Rect area = {16, kCompanionMaxY - 2, 100, 20};   // cuts the sprite on every side
  screenRender(s, f, area, one);
  renderBands(s, f, area, split);
  for (int r = 0; r < 20; r++) TEST_ASSERT_EQUAL_INT(0, memcmp(&one[r * 100], &split[(kCompanionMaxY - 2 + r) * 240 + 16], 100 * 2));
}

static int16_t iabs(int16_t v) { return v < 0 ? (int16_t)-v : v; }

void companion_place_walks_the_edge() {
  const uint32_t lap = kCompanionPerimeter / kCompanionStepPx;   // ticks per lap, from the constants
  const uint32_t tx = kCompanionMaxX / kCompanionStepPx, ty = kCompanionMaxY / kCompanionStepPx;   // ticks per horizontal, vertical side
  TEST_ASSERT_EQUAL_UINT32(2 * (tx + ty), lap);
  for (uint32_t t = 0; t < 2 * lap; t++) {
    CompanionPlace p = companionPlace(t), q = companionPlace(t + 1);
    TEST_ASSERT_TRUE(p.x >= 0 && p.y >= 0 && p.x <= kCompanionMaxX && p.y <= kCompanionMaxY);   // inside the screen, floor kept
    TEST_ASSERT_TRUE(p.y + kCompanionPx <= kSafeH);
    TEST_ASSERT_TRUE(iabs((int16_t)(q.x - p.x)) <= kCompanionStepPx && iabs((int16_t)(q.y - p.y)) <= kCompanionStepPx);   // corners too
    TEST_ASSERT_TRUE(p.x != q.x || p.y != q.y);
    // feet on the nearest edge, and the side is the rotation
    if (p.rot == 0) TEST_ASSERT_EQUAL_INT16(kCompanionMaxY, p.y);        // bottom
    else if (p.rot == 90) TEST_ASSERT_EQUAL_INT16(kCompanionMaxX, p.x);  // right
    else if (p.rot == 180) TEST_ASSERT_EQUAL_INT16(0, p.y);           // top
    else { TEST_ASSERT_EQUAL_UINT16(270, p.rot); TEST_ASSERT_EQUAL_INT16(0, p.x); }   // left
    TEST_ASSERT_TRUE(p.pose < kCompanionPoses);
  }
  CompanionPlace o = companionPlace(0), r = companionPlace(lap);
  TEST_ASSERT_TRUE(o.x == r.x && o.y == r.y && o.rot == r.rot);   // back at the start after one lap
  TEST_ASSERT_EQUAL_INT16(0, o.x); TEST_ASSERT_EQUAL_INT16(kCompanionMaxY, o.y);
  // the four sides in order, counter-clockwise, and the corners between them
  TEST_ASSERT_EQUAL_UINT16(0, companionPlace(tx / 2).rot);
  TEST_ASSERT_EQUAL_UINT16(90, companionPlace(tx + ty / 2).rot);
  TEST_ASSERT_EQUAL_UINT16(180, companionPlace(tx + ty + tx / 2).rot);
  TEST_ASSERT_EQUAL_UINT16(270, companionPlace(2 * tx + ty + ty / 2).rot);
  TEST_ASSERT_TRUE(companionPlace(tx).x == kCompanionMaxX && companionPlace(tx).y == kCompanionMaxY);        // bottom right
  TEST_ASSERT_TRUE(companionPlace(tx + ty).x == kCompanionMaxX && companionPlace(tx + ty).y == 0);        // top right
  TEST_ASSERT_TRUE(companionPlace(2 * tx + ty).x == 0 && companionPlace(2 * tx + ty).y == 0);          // top left
}

void companion_pose_sequence() {
  bool seen[kCompanionPoses] = {};
  uint32_t hover = 0;
  for (uint32_t t = 0; t < (uint32_t)kCompanionCycle * kCompanionPoseTicks; t++) {
    uint8_t p = companionPlace(t).pose;
    TEST_ASSERT_EQUAL_UINT8(p, companionPlace(t + (uint32_t)kCompanionCycle * kCompanionPoseTicks).pose);
    seen[p] = true;
    if (p == 3 && !hover) hover = t;
  }
  for (uint8_t i = 0; i < kCompanionPoses; i++) TEST_ASSERT_TRUE(seen[i]);
  // hover, excited, click one after another, then idle
  TEST_ASSERT_EQUAL_UINT8(5, companionPlace(hover + kCompanionPoseTicks).pose);
  TEST_ASSERT_EQUAL_UINT8(4, companionPlace(hover + 2 * kCompanionPoseTicks).pose);
  TEST_ASSERT_TRUE(companionPlace(hover + 3 * kCompanionPoseTicks).pose < 3);
  TEST_ASSERT_EQUAL_UINT8(0, companionPlace(0).pose); TEST_ASSERT_EQUAL_UINT8(0, companionPlace(1).pose);
  TEST_ASSERT_EQUAL_UINT8(1, companionPlace(2).pose);   // bobbing: 0 then 1
}

// The old and the new box together when the companion moved; nothing when tick, place and pose are the same.
void dirty_companion() {
  Screen s = companionScreen();
  Rect o[8];
  Frame a = {}, b = {};
  TEST_ASSERT_EQUAL_UINT8(0, screenDirty(s, a, b, o, 8));
  b.ms = 1 * kCompanionTickMs;
  TEST_ASSERT_EQUAL_UINT8(1, screenDirty(s, a, b, o, 8));
  assertRect({0, kCompanionMaxY, kCompanionPx + kCompanionStepPx, kCompanionPx}, o[0]);
  b.ms = 0 * kCompanionTickMs; b.timeValid = true; b.hh = 3;   // clock, text: no such items in this screen
  TEST_ASSERT_EQUAL_UINT8(0, screenDirty(s, a, b, o, 8));
  b.ms = 0 * kCompanionTickMs; b.wifiLost = true;
  TEST_ASSERT_EQUAL_UINT8(0, screenDirty(s, a, b, o, 8));
  a.ms = 5000 * kCompanionTickMs; b.ms = 100 * kCompanionTickMs;   // far apart (millis wrap): one rect covering both
  TEST_ASSERT_EQUAL_UINT8(1, screenDirty(s, a, b, o, 2));
}

void crc32_chains() {
  const uint8_t* d = (const uint8_t*)"123456789";
  TEST_ASSERT_EQUAL_HEX32(0xCBF43926u, crc32Add(crc32Add(0, d, 4), d + 4, 5));   // zlib.crc32 chaining
  TEST_ASSERT_EQUAL_HEX32(crc32(d, 9), crc32Add(0, d, 9));
}

static Screen jellyScreen() {
  Screen s = {};
  s.bg = 0xF800; s.n = 1;
  s.items[0] = {componentFind("jelly"), 0, 0, 0, 240, kJellyBoxH, 0, false};
  return s;
}

// The box is all jelly (no screen bg shows), rows below it are the screen bg, and the jelly is lit:
// at tick 0 (mid screen) some pixels are much brighter than the dark background.
void render_jelly_fills_box_and_glows() {
  Screen s = jellyScreen();
  Frame f = {};
  renderBands(s, f, {0, 0, 240, 240}, full);
  int bright = 0;
  for (int y = 0; y < 240; y++)
    for (int x = 0; x < 240; x++) {
      uint16_t p = full[y * 240 + x];
      if (y >= kJellyBoxH) { TEST_ASSERT_EQUAL_HEX16(0xF800, p); continue; }
      TEST_ASSERT_TRUE(p != 0xF800);
      if (((p >> 5) & 63) > 24) bright++;   // green > 24/63: teal or lavender light, never the background
    }
  TEST_ASSERT_TRUE(bright > 300);
  for (int y = 0; y < kJellyBoxH; y += 2)   // half resolution: 2x2 blocks
    for (int x = 0; x < 240; x += 2) {
      uint16_t p = full[y * 240 + x];
      TEST_ASSERT_TRUE(full[y * 240 + x + 1] == p && full[(y + 1) * 240 + x] == p && full[(y + 1) * 240 + x + 1] == p);
    }
  f.ms = 1 * kJellyTickMs;
  static uint16_t other[240 * 240];
  renderBands(s, f, {0, 0, 240, 240}, other);
  TEST_ASSERT_TRUE(memcmp(full, other, sizeof full) != 0);
}

// An odd-placed area (starting on the second row and column of a 2x2 block) draws what a full draw does.
void render_jelly_band_split() {
  static uint16_t one[101 * 37], split[240 * 240];
  Screen s = jellyScreen();
  Frame f = {}; f.ms = 3 * kJellyTickMs;
  Rect area = {71, 95, 101, 37};
  screenRender(s, f, area, one);
  renderBands(s, f, {0, 0, 240, 240}, split);
  for (int r = 0; r < 37; r++) TEST_ASSERT_EQUAL_INT(0, memcmp(&one[r * 101], &split[(95 + r) * 240 + 71], 101 * 2));
}

// One crossing: pulse frames in order, small steps, off screen at the loop seam (no pop), centred at tick 0.
void jelly_place_crosses_diagonally() {
  JellyPlace a = jellyPlace(0);
  TEST_ASSERT_INT_WITHIN(8 * 16, 60 * 16, a.x); TEST_ASSERT_INT_WITHIN(8 * 16, 57 * 16, a.y);
  uint32_t seam = 0;
  for (uint32_t t = 0; t < 400; t++) {
    JellyPlace p = jellyPlace(t), q = jellyPlace(t + 1);
    TEST_ASSERT_EQUAL_UINT8((p.frame + 1) % kJellyFrames, q.frame);
    int32_t c2s2 = (int32_t)p.c * p.c + (int32_t)p.s * p.s;   // a rotation: cos^2 + sin^2 = 1 (Q24)
    TEST_ASSERT_INT_WITHIN(1 << 14, 1 << 24, c2s2);
    TEST_ASSERT_TRUE(p.s > 0 && p.c > 0);                     // tilted up-right, 30..45 degrees
    TEST_ASSERT_TRUE(p.s * 10 > p.c * 5 && p.s < p.c);
    if (q.x < p.x) {   // the seam: from the top right back to the bottom left, both ends off screen
      seam++;
      TEST_ASSERT_TRUE(p.y < -10 * 16 && q.y > 115 * 16 + 10 * 16);
      continue;
    }
    TEST_ASSERT_TRUE(q.y <= p.y);   // always rising, a few px a tick
    TEST_ASSERT_TRUE(q.x - p.x < 4 * 16 && p.y - q.y < 5 * 16);
  }
  TEST_ASSERT_TRUE(seam >= 2);
  // At the seam the whole canvas, tentacle tips too, is off screen: background (green 1..2 of 63) and at most
  // kJellyPlankton 2x2 sparks; any glow colour would add at least 2 to green.
  static uint16_t seamFrame[240 * 240];
  Screen s = jellyScreen();
  uint32_t t = 0;
  while (jellyPlace(t + 1).x >= jellyPlace(t).x) t++;
  for (uint32_t u = t; u <= t + 1; u++) {
    Frame f = {}; f.ms = u * kJellyTickMs;
    renderBands(s, f, {0, 0, 240, kJellyBoxH}, seamFrame);
    int lit = 0;
    for (int i = 0; i < 240 * kJellyBoxH; i++) lit += ((seamFrame[i] >> 5) & 63) > 2;
    TEST_ASSERT_TRUE(lit <= 14 * 4);
  }
}

// Pivot maps to the pivot; one logical pixel along the heading is one pixel up the canvas (v - 1).
void jelly_uv_rotates_about_the_pivot() {
  JellyPlace p = {0, 50 * 16 + 8, 40 * 16 + 8, 3228, 2522};   // ~38 degrees, pivot at the centre of pixel (50, 40)
  int32_t u, v;
  jellyUV(p, 50, 40, &u, &v);
  TEST_ASSERT_INT_WITHIN(2, 22 * 256, u); TEST_ASSERT_INT_WITHIN(2, 16 * 256, v);
  JellyPlace up = {0, 50 * 16 + 8, 40 * 16 + 8, 4096, 0};       // upright: plain offset
  jellyUV(up, 53, 38, &u, &v);
  TEST_ASSERT_EQUAL_INT32(25 * 256, u); TEST_ASSERT_EQUAL_INT32(14 * 256, v);
  JellyPlace q = {0, 0, 0, 0, 4096};                            // 90 degrees: screen +x is canvas -v
  jellyUV(q, 9, -1, &u, &v);                                    // centre (9.5, -0.5) from the pivot
  TEST_ASSERT_EQUAL_INT32(22 * 256 - 128, u); TEST_ASSERT_EQUAL_INT32(16 * 256 - 9 * 256 - 128, v);
}

// Every tick redraws the whole box; the same tick draws nothing.
void dirty_jelly() {
  Screen s = jellyScreen();
  Rect o[8];
  Frame a = {}, b = {};
  TEST_ASSERT_EQUAL_UINT8(0, screenDirty(s, a, b, o, 8));
  b.ms = kJellyTickMs - 1; b.hh = 3;   // still tick 0, and the clock is not in this screen
  TEST_ASSERT_EQUAL_UINT8(0, screenDirty(s, a, b, o, 8));
  b.ms = 1 * kJellyTickMs;
  TEST_ASSERT_EQUAL_UINT8(1, screenDirty(s, a, b, o, 8));
  assertRect({0, 0, 240, kJellyBoxH}, o[0]);
}

static Screen parsed(const char* js) {
  Screen s;
  memset(&s, 0, sizeof s);
  TEST_ASSERT_EQUAL_MESSAGE(ScrErr::Ok, screenParse(js, (uint32_t)strlen(js), &s), js);
  return s;
}
static uint16_t other[240 * 240];
// A layout file draws byte for byte what its x, y twin draws (test/data/layout_bands.json), and the golden pins it.
void layout_render_golden() {
  FILE* fp = fopen("test/data/layout_bands.json", "rb");
  TEST_ASSERT_NOT_NULL(fp);
  static char js[kScreenMax + 1];
  size_t n = fread(js, 1, kScreenMax, fp); fclose(fp); js[n] = 0;
  Frame f = {true, 13, 5, 11, 22, 0};
  Screen a = parsed(js);
  Screen b = parsed("{\"v\":1,\"bg\":\"#101820\",\"items\":[{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":240,\"h\":32,\"c\":\"#203040\"},"
                    "{\"t\":\"datetemp\",\"y\":8},{\"t\":\"clock\",\"x\":12,\"y\":88,\"c\":\"#F2F2F2\",\"h12\":true},{\"t\":\"rect\",\"x\":20,\"y\":212,\"w\":200,\"h\":4,\"c\":\"#3D8BFD\"}]}");
  renderBands(b, f, {0, 0, 240, 240}, other);
  uint32_t c = frameCrc(a, f, "layout_bands");
  TEST_ASSERT_EQUAL_MEMORY(other, full, sizeof full);
  TEST_ASSERT_EQUAL_HEX32(kGoldenLayoutBands, c);
}
// The h12 chain, drawn: item over face over system (Frame.h12).
void h12_chain_item_face_system() {
  Frame f24 = {true, 13, 5}, f12 = {true, 13, 5}; f12.h12 = true;
  const char* own = "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\",\"h12\":true}]}";
  const char* face = "{\"v\":1,\"bg\":\"#000000\",\"h12\":true,\"items\":[{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\"}]}";
  const char* sys = "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\"}]}";
  const char* over = "{\"v\":1,\"bg\":\"#000000\",\"h12\":true,\"items\":[{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\",\"h12\":false}]}";
  renderBands(parsed(own), f24, {0, 0, 240, 240}, other);
  renderBands(parsed(face), f24, {0, 0, 240, 240}, full);   // the face's 12 wins over the system's 24
  TEST_ASSERT_EQUAL_MEMORY(other, full, sizeof full);
  renderBands(parsed(sys), f12, {0, 0, 240, 240}, full);    // nothing below: the system's 12
  TEST_ASSERT_EQUAL_MEMORY(other, full, sizeof full);
  renderBands(parsed(over), f12, {0, 0, 240, 240}, full);   // the item's 24 wins over both
  TEST_ASSERT_FALSE(memcmp(other, full, sizeof full) == 0);
}

// Light theme (render.h uiTheme): the built-in clock face (clock.json: bg and c are the dark bg and fg roles) draws its
// bg and digits in their light values, "--:--" in light faint; a screen with an item that does not follow the theme
// (a picture) keeps its colours, and so does a role-less colour.
void clock_face_light_theme() {
  uint8_t ci = 0;
  while (strcmp(kFaces[ci].name, "clock")) ci++;
  Screen s;
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(kFaces[ci].json, (uint32_t)strlen(kFaces[ci].json), &s));
  Frame f = {}; f.timeValid = true; f.hh = 18; f.mm = 58;
  auto count = [](uint16_t c) { uint32_t n = 0; for (int i = 0; i < 240 * 240; i++) n += full[i] == c; return n; };
  uiTheme(kThemeLight);
  renderBands(s, f, {0, 0, 240, 240}, full);
  TEST_ASSERT_EQUAL_HEX16(kUiLightBg, full[0]);
  TEST_ASSERT_TRUE(count(kUiLightFg) > 1000);
  TEST_ASSERT_EQUAL_UINT32(0, count(kUiFg));
  TEST_ASSERT_EQUAL_UINT32(240 * 240, count(kUiLightBg) + count(kUiLightFg));
  f.timeValid = false;
  renderBands(s, f, {0, 0, 240, 240}, full);
  TEST_ASSERT_TRUE(count(kUiLightFaint) > 0);
  TEST_ASSERT_EQUAL_UINT32(0, count(kUiFaint));
  Screen o = s;   // + a picture: not a themed screen
  o.items[o.n++] = {componentFind("picture"), 0, 0, 0, 0, 0, 0, 0, 0};
  f.timeValid = true;
  renderBands(o, f, {0, 0, 240, 240}, full);
  TEST_ASSERT_EQUAL_HEX16(kUiBg, full[0]);
  TEST_ASSERT_TRUE(count(kUiFg) > 1000);
  // A colour of its own anywhere (a yellow clock, a #FFFFFF one, a navy band, a navy bg): the whole screen stays dark.
  static const char* const kOwn[] = {
      "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"clock\",\"x\":10,\"y\":80,\"c\":\"#FFFF00\",\"size\":76}]}",
      "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"clock\",\"x\":10,\"y\":80,\"c\":\"#FFFFFF\",\"size\":76}]}",
      "{\"v\":1,\"bg\":\"#101820\",\"layout\":\"bands\",\"c\":\"#F2F2F2\",\"items\":[{\"t\":\"rect\",\"slot\":\"top\",\"c\":\"#203040\"},"
      "{\"t\":\"clock\",\"slot\":\"main\"}]}",
      "{\"v\":1,\"bg\":\"#000040\",\"items\":[{\"t\":\"clock\",\"x\":10,\"y\":80,\"c\":\"#F2F2F2\",\"size\":76}]}"};
  for (const char* j : kOwn) {
    Screen own;
    TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(j, (uint32_t)strlen(j), &own));
    static uint16_t dark[240 * 240];
    uiTheme(kThemeDark);
    renderBands(own, f, {0, 0, 240, 240}, dark);
    uiTheme(kThemeLight);
    renderBands(own, f, {0, 0, 240, 240}, full);
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(dark, full, sizeof full, j);
  }
  uiTheme(kThemeDark);
  renderBands(s, f, {0, 0, 240, 240}, full);
  TEST_ASSERT_EQUAL_HEX16(kUiBg, full[0]);
  uiTheme(kThemeNone);
}

// Auto (render.h uiThemeLight): light from sunrise to sunset at the place (Seoul, 21 June: about 05:11 to 19:56), and
// before the clock is set; fixed dark or light whatever the time; never set (kThemeNone): dark, the look before themes.
// uiThemeFlipped says so twice a day, at sunrise and at sunset, not every minute.
void theme_auto_follows_the_sun() {
  sunPlace(37570000, 126980000);
  Frame f = {}; f.timeValid = true; f.mon = 6; f.mday = 21; f.nowUtc = 1782010800;   // 12:00 KST
  auto at = [&f](uint8_t hh, uint8_t mm) {   // nowUtc with it: sunTimes reads the zone from the two
    f.hh = hh; f.mm = mm; f.nowUtc = 1782010800u + ((uint32_t)(hh * 60 + mm) - 720u) * 60u; return uiThemeLight(f); };
  uiTheme(kThemeAuto);
  TEST_ASSERT_TRUE(at(12, 0)); TEST_ASSERT_FALSE(at(0, 0)); TEST_ASSERT_FALSE(at(4, 30)); TEST_ASSERT_TRUE(at(6, 0));
  TEST_ASSERT_TRUE(at(19, 30)); TEST_ASSERT_FALSE(at(20, 30));
  f.timeValid = false; TEST_ASSERT_TRUE(at(0, 0)); f.timeValid = true;
  uiTheme(kThemeDark); TEST_ASSERT_FALSE(at(12, 0));
  uiTheme(kThemeLight); TEST_ASSERT_TRUE(at(0, 0));
  uiTheme(kThemeNone); TEST_ASSERT_FALSE(at(12, 0));
  uiTheme(kThemeAuto);
  at(0, 0); uiThemeFlipped(f);
  int flips = 0;
  for (int m = 1; m < 1440; m++) { at((uint8_t)(m / 60), (uint8_t)(m % 60)); flips += uiThemeFlipped(f); }
  TEST_ASSERT_EQUAL_INT(2, flips);
  // The clock face: light at noon, dark at midnight.
  uint8_t ci = 0;
  while (strcmp(kFaces[ci].name, "clock")) ci++;
  Screen s;
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(kFaces[ci].json, (uint32_t)strlen(kFaces[ci].json), &s));
  at(12, 0); renderBands(s, f, {0, 0, 240, 240}, full); TEST_ASSERT_EQUAL_HEX16(kUiLightBg, full[0]);
  at(0, 0); renderBands(s, f, {0, 0, 240, 240}, full); TEST_ASSERT_EQUAL_HEX16(kUiBg, full[0]);
  uiTheme(kThemeNone);
  sunPlace(0, 0);
}

// Auto far east of Greenwich (UTC+12, +13: the zone from hh:mm vs nowUtc passes midnight UTC): light at local noon,
// dark at local midnight. Auckland (36.85 S, 174.76 E) on 15 January (NZDT, +13) and 15 July (NZST, +12), Fiji (18.14 S,
// 178.44 E, +12) on 15 January, and as a check Seoul (+9) and New York (40.71 N, 74.01 W, -5).
void theme_auto_far_east_and_west() {
  struct Place { const char* name; int32_t lat, lon; uint32_t day0Utc; uint8_t mon; int32_t zoneMin; };
  static const Place kPlaces[] = {
      {"Auckland NZDT", -36850000, 174760000, 1768435200u, 1, 780}, {"Auckland NZST", -36850000, 174760000, 1784073600u, 7, 720},
      {"Fiji", -18140000, 178440000, 1768435200u, 1, 720}, {"Seoul", 37570000, 126980000, 1768435200u, 1, 540},
      {"New York", 40710000, -74010000, 1768435200u, 1, -300}};
  uiTheme(kThemeAuto);
  for (const Place& p : kPlaces) {
    sunPlace(p.lat, p.lon);
    static const uint8_t kHours[] = {12, 0};
    for (uint8_t hh : kHours) {
      Frame f = {}; f.timeValid = true; f.mon = p.mon; f.mday = 15; f.hh = hh; f.mm = 0;
      f.nowUtc = (uint32_t)((int64_t)p.day0Utc + hh * 3600 - p.zoneMin * 60);   // local 15th hh:00
      char m[48]; snprintf(m, sizeof m, "%s %02u:00", p.name, hh);
      TEST_ASSERT_EQUAL_MESSAGE(hh == 12, uiThemeLight(f), m);
    }
  }
  uiTheme(kThemeNone);
  sunPlace(0, 0);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(crc32_chains); RUN_TEST(clock_face_light_theme); RUN_TEST(theme_auto_follows_the_sun); RUN_TEST(theme_auto_far_east_and_west);
  RUN_TEST(cells_fixed_width); RUN_TEST(dirty_one_digit); RUN_TEST(dirty_rollover);
  RUN_TEST(dirty_sync_all_cells); RUN_TEST(dirty_none_same_minute); RUN_TEST(dirty_respects_max);
  RUN_TEST(dirty_h12_leading_blank); RUN_TEST(render_rect_fill); RUN_TEST(render_unsynced_dashes);
  RUN_TEST(render_golden_1234); RUN_TEST(partial_equals_full_day);
  RUN_TEST(partial_equals_full_day_h12); RUN_TEST(partial_equals_full_day_inherit); RUN_TEST(h12_inherit_follows_system_item_wins); RUN_TEST(layout_render_golden); RUN_TEST(h12_chain_item_face_system); RUN_TEST(band_split_matches);
  RUN_TEST(render_companion_transparent_and_solid); RUN_TEST(render_companion_band_split);
  RUN_TEST(companion_place_walks_the_edge); RUN_TEST(companion_pose_sequence); RUN_TEST(dirty_companion);
  RUN_TEST(render_jelly_fills_box_and_glows); RUN_TEST(render_jelly_band_split); RUN_TEST(jelly_place_crosses_diagonally);
  RUN_TEST(jelly_uv_rotates_about_the_pivot); RUN_TEST(dirty_jelly);
  return UNITY_END();
}
