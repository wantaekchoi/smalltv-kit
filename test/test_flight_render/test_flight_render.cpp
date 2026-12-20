#include <unity.h>
#include <string.h>
#include "flight_render.h"
#include "text.h"
#include "ui_tokens.h"

void setUp() {}
void tearDown() {}

static uint8_t g_map[240 * kFlightH / 4];   // the map window's rows, all land unless a test fills it
static uint16_t full[240 * 240], tiled[240 * 240], band[kTilePx];

static int r5(uint16_t c) { return c >> 11; }
static int g6(uint16_t c) { return (c >> 5) & 63; }
static int b5(uint16_t c) { return c & 31; }

// A plan holding one aircraft at (e, n), still, track trk.
static FlightPlan holding(int32_t e, int32_t n, int16_t trk, int32_t alt = 2000) {
  FlightPlan p; p.step(0, false);
  FlightFix f = {}; f.id = 1; strcpy(f.call, "KAL1234"); f.e = e; f.n = n; f.altFt = alt; f.trk = trk;
  p.has = true; p.t = f; p.trailLen = 0;   // set directly: render does not care whether it is on a path
  return p;
}

void alt_colors_follow_the_ramp() {
  uint16_t lo = flightAltColor(1000), mid = flightAltColor(10000), hi = flightAltColor(40000);
  TEST_ASSERT_EQUAL_HEX16(lo, flightAltColor(2000));                  // flat below 2,000 ft
  TEST_ASSERT_TRUE(r5(lo) * 2 > g6(lo) && g6(lo) > b5(lo) * 2);       // orange
  TEST_ASSERT_TRUE(g6(mid) > r5(mid) * 2 && g6(mid) > b5(mid) * 2);  // green
  TEST_ASSERT_TRUE(r5(hi) > 20 && b5(hi) > 20 && g6(hi) < 30);         // magenta
  uint16_t u = flightAltColor(kAltNone);
  TEST_ASSERT_TRUE(r5(u) * 2 == g6(u) || r5(u) * 2 + 1 == g6(u));      // grey
}

void map_rings_home() {
  memset(g_map, 0x55, sizeof g_map);                                     // every pixel value 1 (water)
  FlightPlan p; p.step(0, false);
  for (uint32_t i = 0; i < 240 * 240; i++) full[i] = 0x1234;
  flightRender(p, 0, g_map, {0, 0, 240, 240}, full);
  TEST_ASSERT_EQUAL_INT(20, kFlightTop); TEST_ASSERT_EQUAL_INT(115, kFlightCy);   // 20 + 190 + 20 = the rows that show whole
  TEST_ASSERT_EQUAL_INT(kSafeH, kFlightTop + kFlightH + kFlightBandH);
  TEST_ASSERT_EQUAL_HEX16(0x1189, full[30 * 240 + 10]);                 // water, away from rings
  TEST_ASSERT_EQUAL_HEX16(kUiFg, full[kFlightCy * 240 + kFlightCx]);   // home, the window's centre
  const int cx = kFlightCx, cy = kFlightCy;
  auto at = [](int x, int y) { return full[y * 240 + x]; };
  for (int k = 1; k <= kFlightRingN; k++) {                             // 5, 10 km: 33, 66 px
    int r = k * kFlightRingKm * 1000 / kFlightMPerPx;
    uint16_t ring = at(cx + r, cy);
    TEST_ASSERT_NOT_EQUAL(0x1189, ring);                                 // on the ring, all four axes, same colour
    TEST_ASSERT_EQUAL_HEX16(ring, at(cx - r, cy)); TEST_ASSERT_EQUAL_HEX16(ring, at(cx, cy + r));
    TEST_ASSERT_EQUAL_HEX16(ring, at(cx, cy - r));
    TEST_ASSERT_EQUAL_HEX16(0x1189, at(cx + r + 2, cy - 1));             // 1 px thin
    TEST_ASSERT_EQUAL_HEX16(0x1189, at(cx + r - 2, cy - 1));
  }
  TEST_ASSERT_EQUAL_INT(2, kFlightRingN);                                // 15 km (100 px) would pass the 95 px half height
  TEST_ASSERT_TRUE(3 * kFlightRingKm * 1000 / kFlightMPerPx > kFlightH / 2);
  TEST_ASSERT_NOT_EQUAL(0x1189, at(cx, cy - 66 + kFlightTickPx));        // north tick just inside the outer ring
  TEST_ASSERT_EQUAL_HEX16(0x1189, at(cx, cy - 66 + kFlightTickPx + 1));
  TEST_ASSERT_EQUAL_HEX16(0x1189, at(cx + 3, cy - 64));                  // not a tick off the 30 deg lines
  for (int x = 0; x < 240; x++)
    for (int y = 0; y < 240; y++) {
      int dx = x - cx, dy = y - cy;
      if (y < kFlightTop || y >= kFlightTop + kFlightH) TEST_ASSERT_EQUAL_HEX16(0x1234, at(x, y));   // the bands: not touched
      else if (dx * dx + dy * dy > 68 * 68) TEST_ASSERT_EQUAL_HEX16(0x1189, at(x, y));                // beyond the outer ring: map only
    }
  memset(g_map, 0, sizeof g_map);
}

void icon_drawn_at_position_in_alt_color() {
  FlightPlan p = holding(3000, 0, 90);                                   // 30 px east of home
  flightRender(p, 0, g_map, {0, 0, 240, 240}, full);
  TEST_ASSERT_EQUAL_HEX16(flightAltColor(2000), full[kFlightCy * 240 + kFlightCx + 30]);
  TEST_ASSERT_EQUAL_HEX16(0x0000, full[(kFlightCy - 30) * 240 + kFlightCx + 30]);   // land 3 km north of it
}

// The device draws the window in 13-row bands into a small buffer, the bands apart: together they must add up to
// the whole frame. The trail and icon stay inside the window even when the aircraft is at its edge.
static void whole(const FlightPlan& p, uint16_t* out) { flightRender(p, 0, g_map, {0, 0, 240, 240}, out); flightBands(p, {0, 0, 240, 240}, out); }
void bands_equal_whole() {
  FlightPlan p = holding(-2500, 13500, 315, 3500);                       // 90 px north of home: icon across the top edge
  for (int i = 0; i < 6; i++) { p.trailE[i] = (int16_t)(-150 + i * 20); p.trailN[i] = (int16_t)(1200 + i * 20); }
  p.trailLen = 6; p.trailHead = 6;
  strcpy(p.t.route, "RKPC-RKSS");
  memset(full, 0, sizeof full);   // every row is drawn: 0 in both before
  whole(p, full);
  for (int16_t y = 0; y < 240; y += kTileRows) {
    memset(band, 0, sizeof band);
    flightBands(p, {0, y, 240, kTileRows}, band); memcpy(&tiled[y * 240], band, sizeof band);
  }
  for (int16_t y = kFlightTop; y < kFlightTop + kFlightH; y += 13) {
    int16_t h = kFlightTop + kFlightH - y < 13 ? kFlightTop + kFlightH - y : 13;
    flightRender(p, 0, g_map + (y - kFlightTop) * 60, {0, y, 240, h}, band);   // the device reads just the band's map rows
    memcpy(&tiled[y * 240], band, (size_t)h * 240 * 2);
  }
  TEST_ASSERT_EQUAL_MEMORY(full, tiled, sizeof full);
  for (int x = 0; x < 240; x++) TEST_ASSERT_EQUAL_HEX16(kUiLine, full[(kFlightTop - 1) * 240 + x]);   // the top band's hairline: no icon on it
}

// No map file: the screen still draws (all land, rings, home, aircraft), same as an all-land map.
void no_map_is_land() {
  FlightPlan p = holding(-2500, 3100, 315);
  memset(g_map, 0, sizeof g_map); memset(full, 0, sizeof full); memset(tiled, 0, sizeof tiled);
  flightRender(p, 0, g_map, {0, 0, 240, 240}, full);
  flightRender(p, 0, nullptr, {0, 0, 240, 240}, tiled);
  TEST_ASSERT_EQUAL_MEMORY(full, tiled, sizeof full);
}

void badge_only_touches_its_strip() {
  FlightPlan p = holding(0, -9000, 315);
  for (uint32_t i = 0; i < 240 * 240; i++) full[i] = 0x1234;
  flightBadge(p, {0, 0, 240, 240}, full);
  TEST_ASSERT_EQUAL_HEX16(0x0000, full[0]);
  TEST_ASSERT_EQUAL_HEX16(0x1234, full[kBadgeH * 240 + 5]);
  TEST_ASSERT_NOT_EQUAL(0x0000, full[(kBadgeH / 2) * 240 + 14]);       // the icon
  for (uint32_t i = 0; i < kTilePx; i++) band[i] = 0x1234;
  flightBadge(p, {0, 32, 240, 16}, band);                               // a band below the strip: untouched
  for (uint32_t i = 0; i < kTilePx; i++) TEST_ASSERT_EQUAL_HEX16(0x1234, band[i]);
}

static bool anyIn(int x0, int y0, int w, int h, uint16_t c) {
  for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++) if (full[y * 240 + x] == c) return true;
  return false;
}

// The airline box of call: colour c, and exactly the letters code in fg on it (the digits after it untouched).
static uint16_t ref[240 * 16];
static void airlineBox(const char* call, const char* code, uint16_t c) {
  FlightPlan p = holding(0, -3000, 315, 2440);
  strcpy(p.t.call, call); p.t.route[0] = 0;
  flightBands(p, {0, 0, 240, 240}, full);
  int16_t w = (int16_t)(textWidth(kText16, code) + 4), ty = (kFlightBandH - kText16.h) / 2;
  for (int i = 0; i < 240 * 16; i++) ref[i] = c;
  drawText(kText16, 6, ty, code, kUiFg, {0, 0, 240, 16}, ref);
  for (int y = 1; y < kFlightBandH - 2 && y < 16; y++)
    for (int x = 4; x < 4 + w; x++) TEST_ASSERT_EQUAL_HEX16_MESSAGE(ref[y * 240 + x], full[y * 240 + x], call);
  TEST_ASSERT_TRUE_MESSAGE(full[2 * 240 + 4 + w] != c, call);
}

void bands_box_text_altitude_route() {
  FlightPlan p = holding(0, -3000, 315, 2440);
  strcpy(p.t.route, "RKPC-RKSS");
  for (uint32_t i = 0; i < 240 * 240; i++) full[i] = 0x1234;
  flightBands(p, {0, 0, 240, 240}, full);
  TEST_ASSERT_EQUAL_HEX16(0x041A, full[2 * 240 + 5]);                    // KAL's box, top left
  TEST_ASSERT_TRUE(anyIn(6, 2, 16, 16, kUiFg));                         // "KE" on it (KAL's IATA code)
  TEST_ASSERT_EQUAL_HEX16(0x041A, full[2 * 240 + 23]);                   // two letters wide: 16 + 4 px from x 4
  TEST_ASSERT_TRUE(full[2 * 240 + 24] != 0x041A);
  TEST_ASSERT_TRUE(anyIn(36, 2, 32, 16, kUiFg));                        // "1234" after it
  TEST_ASSERT_TRUE(anyIn(170, 2, 64, 16, flightAltColor(2440)));         // "2400 ft", right, in the altitude colour
  TEST_ASSERT_TRUE(anyIn(6, 211, 24, 16, kUiMuted));                       // "CJU" ...
  TEST_ASSERT_TRUE(anyIn(35, 211, 10, 16, kUiMuted));                      // drawn arrow
  TEST_ASSERT_TRUE(anyIn(51, 211, 24, 16, kUiMuted));                      // ... "GMP"
  TEST_ASSERT_EQUAL_HEX16(0x1234, full[kFlightTop * 240 + 5]);           // the window: not touched
  TEST_ASSERT_EQUAL_HEX16(0x1234, full[(kFlightTop + kFlightH - 1) * 240 + 5]);
  TEST_ASSERT_EQUAL_HEX16(0x0000, full[(kPaintH - 1) * 240 + 5]);        // the band's background down to the last row
  // The same text with the route as IATA already, or a registration (no airline box), or no route.
  FlightPlan q = p; strcpy(q.t.route, "CJU-GMP");
  for (uint32_t i = 0; i < 240 * 240; i++) tiled[i] = 0x1234;
  flightBands(q, {0, 0, 240, 240}, tiled);
  TEST_ASSERT_EQUAL_MEMORY(full, tiled, sizeof full);
  strcpy(q.t.call, "HL8001"); q.t.route[0] = 0;
  flightBands(q, {0, 0, 240, 240}, full);
  TEST_ASSERT_FALSE(anyIn(0, 0, 240, kFlightTop, 0x041A)); TEST_ASSERT_FALSE(anyIn(0, 0, 240, kFlightTop, kUiFaint));
  TEST_ASSERT_TRUE(anyIn(6, 2, 48, 16, kUiFg));
  for (int y = kFlightTop + kFlightH + 1; y < kPaintH; y++)              // no route: the bottom band is empty
    for (int x = 0; x < 240; x++) TEST_ASSERT_EQUAL_HEX16(0x0000, full[y * 240 + x]);
  strcpy(q.t.call, "XYZ12");                                             // a prefix not in the table: the neutral box
  flightBands(q, {0, 0, 240, 240}, full);
  TEST_ASSERT_EQUAL_HEX16(kUiFaint, full[2 * 240 + 5]);
  TEST_ASSERT_EQUAL_HEX16(kUiFaint, full[2 * 240 + 31]);                   // its three ICAO letters: 24 + 4 px
  airlineBox("AAR8941", "OZ", 0x9925);                                   // Asiana: OZ, not AAR
  airlineBox("JJA1301", "7C", 0xE300);
  airlineBox("ESR201", "ZE", 0xD0E4);
  airlineBox("CPA411", "CX", kUiFaint);                                    // a known code on the neutral box
  airlineBox("QQQ1", "QQQ", kUiFaint);                                     // unknown: ICAO as sent
  FlightPlan none; none.step(0, false);                                  // no target: bands blank but for the hairlines
  flightBands(none, {0, 0, 240, 240}, full);
  TEST_ASSERT_FALSE(anyIn(0, 0, 240, kFlightTop - 1, kUiFg));
}

// The bands are redrawn only when the key moves: not for movement, trail or time; yes for the route, a new
// altitude bucket (100 ft), another target, or none.
void band_key_changes_only_with_the_text() {
  FlightPlan p = holding(0, -3000, 315, 2440);
  uint32_t k = flightBandsKey(p);
  FlightPlan m = p; m.t.e += 900; m.t.n -= 400; m.trailLen = 3; m.t.gsKt = 150; m.t.trk = 300;
  TEST_ASSERT_EQUAL_UINT32(k, flightBandsKey(m));
  m.t.altFt = 2449; TEST_ASSERT_EQUAL_UINT32(k, flightBandsKey(m));    // same 2400 ft
  m.t.altFt = 2450; TEST_ASSERT_NOT_EQUAL(k, flightBandsKey(m));       // 2500 ft
  m = p; strcpy(m.t.route, "RKPC-RKSS"); TEST_ASSERT_NOT_EQUAL(k, flightBandsKey(m));   // the route came
  m = p; strcpy(m.t.call, "KAL1235"); TEST_ASSERT_NOT_EQUAL(k, flightBandsKey(m));     // another target
  m = p; m.t.altFt = kAltNone; TEST_ASSERT_NOT_EQUAL(k, flightBandsKey(m));
  m = p; m.has = false; TEST_ASSERT_NOT_EQUAL(k, flightBandsKey(m));
  FlightPlan a; a.step(0, false);
  m.t.altFt = 1;
  TEST_ASSERT_EQUAL_UINT32(flightBandsKey(a), flightBandsKey(m));       // no target: one key whatever t holds
}

// The theme as uiDay() has it (render.h): light draws the paper map, light bands and the light strip; dark as before.
void flight_follows_the_theme() {
  memset(g_map, 0x55, sizeof g_map);   // water
  FlightPlan p = holding(3000, 2000, 90);
  Frame f = {}; f.timeValid = true; f.hh = 12;
  uiTheme(kThemeLight); uiThemeFlipped(f);
  flightRender(p, 0, g_map, {0, 0, 240, 240}, full); flightBands(p, {0, 0, 240, 240}, full);
  TEST_ASSERT_TRUE(full[30 * 240 + 10] != 0x1189);
  TEST_ASSERT_EQUAL_HEX16(kUiLightFg, full[kFlightCy * 240 + kFlightCx]);
  TEST_ASSERT_EQUAL_HEX16(kUiLightBg, full[2 * 240 + 140]);
  flightBadge(p, {0, 0, 240, 240}, full);
  TEST_ASSERT_TRUE(full[2 * 240 + 200] != 0x0000);
  uiTheme(kThemeDark); uiThemeFlipped(f);
  flightRender(p, 0, g_map, {0, 0, 240, 240}, full); flightBands(p, {0, 0, 240, 240}, full);
  TEST_ASSERT_EQUAL_HEX16(0x1189, full[30 * 240 + 10]);
  TEST_ASSERT_EQUAL_HEX16(kUiBg, full[2 * 240 + 140]);
  uiTheme(kThemeNone); uiThemeFlipped(f);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(flight_follows_the_theme);
  RUN_TEST(alt_colors_follow_the_ramp);
  RUN_TEST(map_rings_home);
  RUN_TEST(no_map_is_land);
  RUN_TEST(icon_drawn_at_position_in_alt_color);
  RUN_TEST(bands_equal_whole);
  RUN_TEST(badge_only_touches_its_strip);
  RUN_TEST(bands_box_text_altitude_route);
  RUN_TEST(band_key_changes_only_with_the_text);
  return UNITY_END();
}
