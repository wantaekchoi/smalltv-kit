// The transit feature's portable part on the contract's goldens (docs/adr/0010-one-model-clean-architecture.md 2.11):
// the area pack contract/fixtures/pack/line.pack (studio/area.py's output, checked there byte for byte) and the relay's
// golden bundles contract/fixtures/bundle/*.json. The pack streams through PackCheck in any chunking and loads into a
// face block; every golden bundle parses for its own version and is refused for another; vehicles move on along the
// track, departures count down, and the two views draw. TRANSIT_PPM=<dir> writes the frames.
#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bundle.h"
#include "crc32.h"
#include "face_rotate.h"
#include "flight_render.h"
#include "pack.h"
#include "poll_sched.h"
#include "screen_file.h"
#include "transit_view.h"
#include "ui_tokens.h"

void setUp() {}
void tearDown() {}

static uint8_t g_pack[kPackMaxB];
static uint32_t g_packB;
static uint16_t full[240 * 240], band[kTilePx];
static PackHead g_head;

static uint32_t readFile(const char* path, void* out, uint32_t cap) {
  FILE* f = fopen(path, "rb");
  TEST_ASSERT_NOT_NULL_MESSAGE(f, path);
  uint32_t n = (uint32_t)fread(out, 1, cap, f);
  fclose(f);
  return n;
}
static void loadPack() {
  g_packB = readFile("contract/fixtures/pack/line.pack", g_pack, sizeof g_pack);
  TEST_ASSERT_EQUAL_STRING("ok", packHead(g_pack, g_packB, &g_head));
}
// The area version the area tool wrote (contract/fixtures/area/line.json built.v).
static uint16_t areaV() {
  static char b[16384];
  uint32_t n = readFile("contract/fixtures/area/line.json", b, sizeof b - 1);
  b[n] = 0;
  const char* p = strstr(b, "\"v\": ");
  TEST_ASSERT_NOT_NULL(p);
  return (uint16_t)atoi(p + 5);
}
static bool rows(uint8_t zoom, int16_t y, int16_t n, uint8_t* out) {
  if (y < 0 || y + n > kMapH) return false;
  memcpy(out, g_pack + kPackHeadB + zoom * kPackMapB + (uint32_t)y * (kMapW / 4), (size_t)n * (kMapW / 4));
  return true;
}
static uint32_t g_labelsOff;
static bool label(uint8_t id, uint8_t r0, uint8_t n, uint8_t* out) {
  const TransitState* s = transitState();
  uint32_t stride = (s->labelW[id] + 7) / 8;
  memcpy(out, g_pack + g_labelsOff + transitLabelOff(*s, id) + r0 * stride, n * stride);
  return true;
}
static Screen face(const char* t) {
  Screen s;
  char js[96];
  snprintf(js, sizeof js, "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"%s\"}]}", t);
  TEST_ASSERT_EQUAL_INT((int)ScrErr::Ok, (int)screenParse(js, (uint32_t)strlen(js), &s));
  return s;
}
static Frame frameAt(uint32_t ms) {
  Frame f = {}; f.ms = ms; f.timeValid = true; f.hh = 8; f.mm = 3; f.mon = 12; f.mday = 7; f.nowUtc = 1796630600;
  return f;
}
static void leave() {
  Screen e;
  const char* js = "{\"v\":1,\"bg\":\"#000000\",\"items\":[]}";
  TEST_ASSERT_EQUAL_INT((int)ScrErr::Ok, (int)screenParse(js, (uint32_t)strlen(js), &e));
  screenRender(e, frameAt(0), {0, 0, 1, 1}, band);
}
// What feature.cpp load() does, from the golden pack.
static TransitState* enter(const Screen& s) {
  leave();
  screenRender(s, frameAt(0), {0, 0, 1, 1}, band);   // the block is taken on the first draw
  GenHead* h = transitBlock();
  TEST_ASSERT_NOT_NULL(h);
  TransitState& st = *genBody<TransitState>(h);
  memset(&st, 0, sizeof st);
  uint32_t bits = packTables(st, g_head, g_pack + packTablesOff());
  g_labelsOff = packTablesOff() + packTablesB(g_head);
  TEST_ASSERT_EQUAL_UINT32(g_packB - 4, g_labelsOff + bits);   // the tables and labels are the whole file
  st.rows = rows;
  st.label = label;
  h->ready = kTransitReady;
  return &st;
}
static void draw(const Screen& s, const Frame& f) {
  for (int16_t y = 0; y < 240; y += kTileRows) {
    screenRender(s, f, {0, y, 240, kTileRows}, band);
    memcpy(&full[y * 240], band, sizeof band);
  }
}
static void ppm(const char* name) {
  const char* dir = getenv("TRANSIT_PPM");
  if (!dir) return;
  char path[512];
  snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
  FILE* fp = fopen(path, "wb");
  if (!fp) return;
  fprintf(fp, "P6 240 240 255\n");
  for (int i = 0; i < 240 * 240; i++) {
    uint16_t p = full[i];
    uint8_t rgb[3] = {(uint8_t)((p >> 11) << 3), (uint8_t)(((p >> 5) & 63) << 2), (uint8_t)((p & 31) << 3)};
    fwrite(rgb, 1, 3, fp);
  }
  fclose(fp);
}
static uint32_t bundle(const char* name, char* out, uint32_t cap) {
  char path[128];
  snprintf(path, sizeof path, "contract/fixtures/bundle/%s", name);
  return readFile(path, out, cap);
}

// The pack streams in any chunking: the head, the size and the crc are checked as it comes.
static void pack_streams_and_checks() {
  loadPack();
  TEST_ASSERT_EQUAL_UINT16(areaV(), g_head.v);
  TEST_ASSERT_EQUAL_UINT8(2, g_head.routes);
  TEST_ASSERT_EQUAL_UINT8(2, g_head.board);
  const uint32_t chunks[] = {1u, 7u, 1460u, 70000u};
  for (uint32_t chunk : chunks) {
    PackCheck c;
    for (uint32_t o = 0; o < g_packB; o += chunk) c.add(g_pack + o, g_packB - o < chunk ? g_packB - o : chunk);
    PackHead h{};
    TEST_ASSERT_EQUAL_STRING("ok", c.end(&h));
    TEST_ASSERT_EQUAL_UINT16(g_head.v, h.v);
  }
  PackCheck bad;
  g_pack[1000] ^= 1;
  bad.add(g_pack, g_packB);
  g_pack[1000] ^= 1;
  PackHead h{};
  TEST_ASSERT_EQUAL_STRING("crc", bad.end(&h));
  PackCheck cut;
  cut.add(g_pack, 100);
  TEST_ASSERT_EQUAL_STRING("size", cut.end(&h));
  uint8_t head[kPackHeadB];
  memcpy(head, g_pack, sizeof head);
  head[4] = 9;
  TEST_ASSERT_EQUAL_STRING("format", packHead(head, g_packB, &h));
}

static void tables_load() {
  loadPack();
  TransitState& s = *enter(face("transit_map"));
  TEST_ASSERT_EQUAL_UINT8(kTransitOk, s.err);
  TEST_ASSERT_EQUAL_UINT8(5, s.rStopN[0]);   // R1: five stops
  TEST_ASSERT_EQUAL_UINT8(0, s.rStopN[1]);   // B7: a board route, no track
  TEST_ASSERT_EQUAL_UINT8(kModeSubway, s.route[0].mode);
  for (uint8_t i = 1; i < 5; i++) TEST_ASSERT_TRUE(s.ptM[s.stop[i].pt] > s.ptM[s.stop[i - 1].pt]);
  TEST_ASSERT_EQUAL_INT16(160, s.ptX[s.stop[2].pt]);   // Charlie is the origin: the map's centre
  TEST_ASSERT_EQUAL_INT16(160, s.ptY[s.stop[2].pt]);
  for (uint8_t i = 0; i < s.nLabel; i++) TEST_ASSERT_TRUE(s.labelW[i] >= 1 && s.labelW[i] <= kLabelW);
}

// Every golden bundle parses for its own version and is refused for another; the rows land in the block.
static void goldens_parse() {
  loadPack();
  static char b[4096];
  const char* names[] = {"map.json", "board.json", "empty.json", "gtfs-map.json", "gtfs-board.json", "seoul-map.json", "bus-board.json"};
  for (const char* n : names) {
    uint32_t len = bundle(n, b, sizeof b);
    const char* p = strstr(b, "\"v\":");
    uint16_t v = (uint16_t)atoi(p + 4);
    TransitState s = {};
    BundleOut o{};
    FlightFix fx[kAirMax];
    TEST_ASSERT_TRUE_MESSAGE(bundleParse(b, len, v, 100000, &s, fx, kAirMax, &o) >= 0, n);
    TEST_ASSERT_TRUE_MESSAGE(o.nextS >= kNextMinS && o.nextS <= kNextMaxS, n);
    TEST_ASSERT_EQUAL_INT_MESSAGE(-2, bundleParse(b, len, (uint16_t)(v + 1), 100000, &s, fx, kAirMax, &o), n);
  }
  TransitState s = {};
  FlightFix fx[kAirMax];
  BundleOut o{};
  uint32_t len = bundle("map.json", b, sizeof b);
  TEST_ASSERT_EQUAL_INT(5, bundleParse(b, len, 4660, 100000, &s, fx, kAirMax, &o));
  TEST_ASSERT_EQUAL_UINT8(3, s.nVeh);
  TEST_ASSERT_EQUAL_UINT8(2, s.nAir);
  TEST_ASSERT_EQUAL_UINT8(2, o.fxN);
  TEST_ASSERT_EQUAL_STRING("KAL123", fx[0].call);
  TEST_ASSERT_EQUAL_STRING("RKPC-RKSS", fx[0].route);
  TEST_ASSERT_EQUAL_INT32(1200, fx[0].e);
  TEST_ASSERT_EQUAL_INT32(-3400, fx[0].n);
  TEST_ASSERT_EQUAL_INT16(-1, fx[1].trk);
  TEST_ASSERT_EQUAL_UINT8(kLabelText, s.veh[2].head);   // "X 9": a text slot
  TEST_ASSERT_EQUAL_STRING("X 9", transitText(s, s.veh[2].head));
  TEST_ASSERT_EQUAL_UINT32(88000, s.atMs);   // age 12 s
  TEST_ASSERT_EQUAL_STRING("GTFS-RT", s.src);
  len = bundle("board.json", b, sizeof b);
  TEST_ASSERT_EQUAL_INT(4, bundleParse(b, len, 4660, 100000, &s, nullptr, 0, &o));
  TEST_ASSERT_EQUAL_UINT8(4, s.nDep);
  TEST_ASSERT_EQUAL_UINT8(1, s.nText);   // "N12"
  TEST_ASSERT_EQUAL_UINT8(kFlagLive | kFlagCancel, s.dep[3].flags);
  // a cut body: refused, and no half-written rows stay
  TEST_ASSERT_EQUAL_INT(-1, bundleParse(b, len - 9, 4660, 100000, &s, nullptr, 0, &o));
  TEST_ASSERT_EQUAL_UINT8(0, s.nDep);
  TEST_ASSERT_EQUAL_INT(-1, bundleParse("[1,2]", 5, 4660, 0, &s, nullptr, 0, &o));
  TEST_ASSERT_EQUAL_INT(-1, bundleParse("{\"age\":1}", 9, 4660, 0, &s, nullptr, 0, &o));   // no v
}

// A vehicle moves on along the track from where the bundle put it; a departure counts down.
static void vehicles_move_departures_count() {
  loadPack();
  static char b[4096];
  TransitState& s = *enter(face("transit_map"));
  uint32_t len = bundle("gtfs-map.json", b, sizeof b);
  BundleOut o{};
  TEST_ASSERT_TRUE(bundleParse(b, len, g_head.v, 50000, &s, nullptr, 0, &o) > 0);
  TEST_ASSERT_EQUAL_UINT8(2, s.nVeh);
  const Vehicle& v = s.veh[0];   // southbound, Bravo -> Charlie, 153/255, 100 s to go
  int32_t x0, y0, x1, y1, dx, dy;
  TEST_ASSERT_TRUE(transitPos(s, v, 50000, &x0, &y0, &dx, &dy));
  TEST_ASSERT_TRUE(dy > 0);   // heading south: down the map
  TEST_ASSERT_TRUE(transitPos(s, v, 100000, &x1, &y1));
  TEST_ASSERT_TRUE(y1 > y0);
  TEST_ASSERT_TRUE(transitPos(s, v, 500000, &x1, &y1));
  TEST_ASSERT_EQUAL_INT32(s.ptY[s.stop[2].pt], y1);   // there, and it stays
  len = bundle("gtfs-board.json", b, sizeof b);
  TEST_ASSERT_TRUE(bundleParse(b, len, g_head.v, 50000, &s, nullptr, 0, &o) > 0);
  TEST_ASSERT_EQUAL_INT32(130, transitLeftS(s, s.dep[0], 50000));
  TEST_ASSERT_EQUAL_INT32(100, transitLeftS(s, s.dep[0], 80000));
  TEST_ASSERT_EQUAL_INT32(640, transitLeftS(s, s.dep[2], 50000));   // 700 s, a minute early
}

static uint32_t count(uint16_t c, Rect r) {
  uint32_t n = 0;
  for (int y = r.y; y < r.y + r.h; y++)
    for (int x = r.x; x < r.x + r.w; x++) n += full[y * 240 + x] == c;
  return n;
}

// The two views draw: the map with the route's colour on the vehicles, the board's rows with the route's bar.
static void views_draw() {
  loadPack();
  static char b[4096];
  for (uint8_t th = 0; th < 2; th++) {
    uiTheme(th ? kThemeLight : kThemeDark);
    Screen m = face("transit_map");
    TransitState& s = *enter(m);
    uint32_t len = bundle("gtfs-map.json", b, sizeof b);
    BundleOut o{};
    TEST_ASSERT_TRUE(bundleParse(b, len, g_head.v, 0, &s, nullptr, 0, &o) > 0);
    draw(m, frameAt(1000));
    ppm(th ? "map_light" : "map_dark");
    uint16_t c = th ? s.route[0].light : s.route[0].dark;
    TEST_ASSERT_TRUE(count(c, {0, 20, 240, 190}) > 20);   // the live vehicle's dot
    Screen bd = face("board");
    TransitState& t = *enter(bd);
    len = bundle("gtfs-board.json", b, sizeof b);
    TEST_ASSERT_TRUE(bundleParse(b, len, g_head.v, 0, &t, nullptr, 0, &o) > 0);
    draw(bd, frameAt(1000));
    ppm(th ? "board_light" : "board_dark");
    // two board stops: one a page, every 5 s; the first row is the stop's name, its departures under it
    const uint16_t c0 = th ? t.route[0].light : t.route[0].dark, c1 = th ? t.route[1].light : t.route[1].dark;
    TEST_ASSERT_TRUE(count(c0, {6, 20, 4, 190}) >= 16 * 5);   // a bar a row
    TEST_ASSERT_EQUAL_UINT32(0, count(c0, {6, 20, 4, 24}));   // not on the name's row
    TEST_ASSERT_EQUAL_UINT32(0, count(c1, {6, 20, 4, 190}));
    draw(bd, frameAt(7000));
    TEST_ASSERT_TRUE(count(c1, {6, 20, 4, 190}) >= 16 * 2);
    TEST_ASSERT_EQUAL_UINT32(0, count(c0, {6, 20, 4, 190}));
  }
  uiTheme(kThemeNone);
  leave();
}

// A frame's whole second just before the bundle came (atMs 5500, the frame at 5600 counts from 5000): no wrap.
static void countdown_before_the_bundle() {
  TransitState s = {};
  s.atMs = 5500;
  Departure d = {0, 0, 0, kFlagLive, 100, 0};
  TEST_ASSERT_EQUAL_INT32(100, transitLeftS(s, d, 5600 / 1000 * 1000));
  TEST_ASSERT_EQUAL_INT32(99, transitLeftS(s, d, 6600));
}

// An unknown key's value nested deeper than a bundle ever is: refused, no deep recursion.
static void deep_nesting_refused() {
  static char b[2200];
  int n = 0;
  n += snprintf(b, sizeof b, "{\"v\":1,\"x\":");
  for (int i = 0; i < 1000; i++) b[n++] = '[';
  for (int i = 0; i < 1000; i++) b[n++] = ']';
  b[n++] = '}';
  TransitState s = {};
  BundleOut o{};
  TEST_ASSERT_EQUAL_INT(-1, bundleParse(b, (uint32_t)n, 1, 0, &s, nullptr, 0, &o));
  TEST_ASSERT_EQUAL_INT(0, bundleParse("{\"v\":1,\"x\":[[[1]]]}", 21, 1, 0, &s, nullptr, 0, &o));   // three deep is fine
}

// Aircraft on the map view: the bundle's air rows projected onto the near map (25 m/px, the origin at its centre),
// moved on along their track for at most kAirDrMs, off the map refused; the one inside the window is drawn with its
// callsign (a text slot), in its altitude colour.
static void aircraft_on_the_map() {
  loadPack();
  char b[400];
  int n = snprintf(b, sizeof b, "{\"v\":%u,\"age\":0,\"next\":30,\"air\":[[1000,500,3000,180,90,\"TST1\",\"\"],"
                   "[-1000,-4500,3000,180,90,\"FAR1\",\"\"],[0,0,3000,10,0,\"\",\"\"],[300,300,3000,200,-1,\"\",\"\"]]}", g_head.v);
  Screen m = face("transit_map");
  TransitState& s = *enter(m);
  BundleOut o{};
  TEST_ASSERT_EQUAL_INT(4, bundleParse(b, (uint32_t)n, g_head.v, 0, &s, nullptr, 0, &o));
  TEST_ASSERT_EQUAL_UINT8(4, s.nAir);
  TEST_ASSERT_EQUAL_STRING("TST1", transitText(s, s.air[0].head));
  TEST_ASSERT_EQUAL_UINT8(kLabelNone, s.air[2].head);   // no callsign: no label
  int32_t x, y;
  TEST_ASSERT_TRUE(transitAirPos(s, s.air[0], 0, &x, &y));
  TEST_ASSERT_EQUAL_INT32(160 + 40, x);   // 1,000 m east
  TEST_ASSERT_EQUAL_INT32(160 - 20, y);   // 500 m north
  TEST_ASSERT_TRUE(transitAirPos(s, s.air[0], 10000, &x, &y));
  TEST_ASSERT_EQUAL_INT32(160 + 77, x);   // 180 kt east for 10 s: 926 m more
  TEST_ASSERT_FALSE(transitAirPos(s, s.air[0], 60000, &x, &y));   // 6.6 km east: off the near map
  TEST_ASSERT_FALSE(transitAirPos(s, s.air[1], 0, &x, &y));       // 4.5 km south: off it
  int32_t y2;
  TEST_ASSERT_TRUE(transitAirPos(s, s.air[2], kAirDrMs, &x, &y));
  TEST_ASSERT_TRUE(transitAirPos(s, s.air[2], kAirDrMs * 5, &x, &y2));
  TEST_ASSERT_EQUAL_INT32(160 - 25, y);   // 10 kt north for 120 s: 617 m, then it stops
  TEST_ASSERT_EQUAL_INT32(y, y2);
  TEST_ASSERT_TRUE(transitAirPos(s, s.air[3], 60000, &x, &y));   // no track: it stays
  TEST_ASSERT_EQUAL_INT32(160 + 12, x);
  // the window shows near-map x 40..279, y 65..254 from screen (0, 20): TST1 at screen (160, 95)
  draw(m, frameAt(0));
  ppm("map_air");
  const uint16_t c = flightAltColor(3000, false);
  TEST_ASSERT_TRUE(count(c, {150, 85, 21, 21}) > 10);   // the icon
  TEST_ASSERT_TRUE(count(c, {170, 87, 50, 16}) > 10);   // its callsign to the right
  TEST_ASSERT_EQUAL_UINT32(0, count(c, {0, 200, 240, 10}));   // FAR1 is not drawn at the window's edge
  leave();
}

// The map and the board are both built-in faces, the board right after the map, so the rotation shows both. A choice
// saved by a build without the board face (the same list less it) reads as every face, not as a mask one bit off.
static void both_views_are_faces() {
  int m = -1, b = -1;
  uint32_t old = kRotateHash0;
  for (uint8_t i = 0; i < faceCount(); i++) {
    if (!strcmp(kFaces[i].name, "transit")) m = i;
    if (!strcmp(kFaces[i].name, "board")) b = i;
    else old = rotateHashName(old, kFaces[i].name);
  }
  TEST_ASSERT_TRUE(m >= 0);
  TEST_ASSERT_EQUAL_INT(m + 1, b);
  Screen s;
  TEST_ASSERT_EQUAL_INT((int)ScrErr::Ok, (int)screenParse(kFaces[b].json, (uint32_t)strlen(kFaces[b].json), &s));
  leave();
  screenRender(s, frameAt(0), {0, 0, 1, 1}, band);
  TEST_ASSERT_EQUAL_UINT8(kViewBoard, transitView());
  TEST_ASSERT_EQUAL_INT8(b, FaceRotate::next(rotateSet(0), (int8_t)m));
  Settings set; settingsDefaults(&set);
  set.rotateFaces = 1u << m; set.facesHash = rotateHashFold(old);
  TEST_ASSERT_EQUAL_HEX32(0, rotateFacesOf(set));
  leave();
}

// Six board stops, the contract's most: the pack's head and the bundle take them, a seventh is refused (the pack) or
// dropped (its row). Every page is shown within the rotation's shortest turn; a pack without board stops says so.
static void six_board_stops() {
  loadPack();
  uint8_t head[kPackHeadB];
  memcpy(head, g_pack, sizeof head);
  PackHead h{};
  for (uint8_t n = 0; n <= 6; n++) { head[32] = n; TEST_ASSERT_EQUAL_STRING("ok", packHead(head, 0, &h)); }
  head[32] = 7;
  TEST_ASSERT_EQUAL_STRING("range", packHead(head, 0, &h));
  Screen bd = face("board");
  TransitState& s = *enter(bd);
  char b[400];
  int n = snprintf(b, sizeof b, "{\"v\":%u,\"age\":0,\"next\":300,\"dep\":[[0,0,0,600,0,1],[0,0,5,600,0,1],[0,0,6,600,0,1]]}", g_head.v);
  BundleOut o{};
  TEST_ASSERT_EQUAL_INT(2, bundleParse(b, (uint32_t)n, g_head.v, 0, &s, nullptr, 0, &o));
  TEST_ASSERT_EQUAL_UINT8(5, s.dep[1].stop);
  s.nBoard = 6;
  int shown = 0;
  const uint16_t c = s.route[0].dark;
  for (uint32_t ms = 0; ms < rotateMs(kRotate30s); ms += 1000) { draw(bd, frameAt(ms)); shown += count(c, {6, 44, 4, 24}) > 0; }
  TEST_ASSERT_EQUAL_INT(10, shown);   // stops 0 and 5, 5 s each
  s.nBoard = 0; s.nDep = 0;
  draw(bd, frameAt(0));
  TEST_ASSERT_TRUE(count(kUiWarn, {120, 210, 120, 20}) > 0);   // "NO STOP" in the bottom band
  leave();
}

// One stop with one or two departures: the route and the time at twice the size, in rows of 72 px; a third departure, or
// a second stop, brings the 24 px rows back.
static void one_stop_big_rows() {
  loadPack();
  Screen bd = face("board");
  TransitState& s = *enter(bd);
  char b[400];
  int n = snprintf(b, sizeof b, "{\"v\":%u,\"age\":0,\"next\":300,\"dep\":[[0,0,0,360,0,1],[0,0,0,1020,0,1],[0,0,0,1600,0,1]]}", g_head.v);
  BundleOut o{};
  TEST_ASSERT_EQUAL_INT(3, bundleParse(b, (uint32_t)n, g_head.v, 0, &s, nullptr, 0, &o));
  const uint16_t c = s.route[0].dark;
  s.nBoard = 1;
  draw(bd, frameAt(0));
  TEST_ASSERT_EQUAL_UINT32(4 * 16 * 3, count(c, {6, 20, 4, 190}));   // three bars of 16 px
  const uint32_t small = count(c, {14, 22, 226, 24}), t1 = count(kUiFg, {120, 22, 120, 24});
  s.nDep = 2;
  draw(bd, frameAt(0));
  ppm("board_big");
  TEST_ASSERT_EQUAL_UINT32(4 * 64 * 2, count(c, {6, 20, 4, 190}));   // two bars of 64 px
  TEST_ASSERT_EQUAL_UINT32(4 * small, count(c, {14, 22, 226, 36}));   // the route's label, every pixel four
  TEST_ASSERT_TRUE(t1 > 0 && count(kUiFg, {120, 58, 120, 36}) >= 4 * t1);   // the time
  s.nBoard = 2;
  draw(bd, frameAt(0));
  TEST_ASSERT_EQUAL_UINT32(4 * 16 * 2, count(c, {6, 20, 4, 190}));
  leave();
}

// The board's aircraft rows: the takeover's aircraft (the state's plan), at most two, in their place by the time left
// among the departures, gone once past; nothing without one. The line runs north, 2 km east of the origin.
static void aircraft_on_the_board() {
  loadPack();
  char b[400];
  int n = snprintf(b, sizeof b, "{\"v\":%u,\"age\":0,\"next\":300,\"src\":\"TEST\",\"dep\":[[0,0,0,120,0,1],[0,0,0,600,0,1],[0,0,0,900,0,1]]}", g_head.v);
  Screen bd = face("board");
  FlightPlan p;   // before enter(): the block points at it until leave()
  const FlightPath line = {2000, 0, 0};
  const Rect name = {6, 22, 14, 24}, row1 = {6, 46, 14, 24}, row2 = {6, 70, 14, 24}, row3 = {6, 94, 14, 24}, row4 = {6, 118, 14, 24};
  for (uint8_t th = 0; th < 2; th++) {
    uiTheme(th ? kThemeLight : kThemeDark);
    TransitState& s = *enter(bd);
    BundleOut o{};
    TEST_ASSERT_EQUAL_INT(3, bundleParse(b, (uint32_t)n, g_head.v, 0, &s, nullptr, 0, &o));
    const uint16_t c = th ? s.route[0].light : s.route[0].dark, air = flightAltColor(3000, th);
    auto rows4 = [&](bool a, bool d, bool e, bool f) {   // which rows are aircraft
      const bool want[4] = {a, d, e, f};
      const Rect at[4] = {row1, row2, row3, row4};
      for (int i = 0; i < 4; i++) {
        TEST_ASSERT_EQUAL_INT(want[i], count(air, at[i]) > 10);
        if (want[i]) TEST_ASSERT_EQUAL_UINT32(0, count(c, {6, at[i].y, 4, 24}));
      }
      TEST_ASSERT_EQUAL_UINT32(0, count(air, name));
    };
    draw(bd, frameAt(1000));
    rows4(false, false, false, false);              // no plan (the studio)
    s.plan = &p;
    p = FlightPlan();
    draw(bd, frameAt(1000));
    rows4(false, false, false, false);              // no aircraft
    TEST_ASSERT_TRUE(count(c, {6, 94, 4, 24}) > 0);   // the third departure
    FlightFix f[3] = {};
    for (int i = 0; i < 3; i++) {
      f[i].id = 1 + i; f[i].altFt = 3000; f[i].gsKt = 140; f[i].e = 2000; f[i].n = -12000 - 8000 * i;   // 166, 277, 388 s
      snprintf(f[i].call, sizeof f[i].call, i ? "XUM259%d" : "JNA10%d", i);
    }
    strcpy(f[0].route, "RJCC-ROAH");
    p.onFix(f, 3, 0, line);
    draw(bd, frameAt(1000));
    ppm(th ? "board_air_light" : "board_air_dark");
    TEST_ASSERT_TRUE(count(th ? uiLightOf(kUiFg) : kUiFg, {44, 70, 24, 24}) > 10);   // the number, in the theme's ink
    rows4(false, true, true, false);                // 2 min, the two aircraft, 10 min; the third aircraft is left out
    TEST_ASSERT_TRUE(count(c, {6, 118, 4, 24}) > 0);
    draw(bd, frameAt(200000));                      // the first is past, the first departure gone: 1 min and 3 min
    rows4(true, true, false, false);
  }
  uiTheme(kThemeNone);
  leave();
}

// The board's answer carries no aircraft: a good board poll is followed at once by one for them, then by the board's
// own wait. Without aircraft in the area, after a failure or on another view nothing changes.
static void board_polls_ask_for_aircraft_too() {
  uint16_t rest = 0;
  TEST_ASSERT_EQUAL_UINT8(kViewBoard, transitWants(kViewBoard, true, rest));
  TEST_ASSERT_EQUAL_UINT32(1, transitNextMs(kViewBoard, kViewBoard, true, true, 90, &rest));
  TEST_ASSERT_EQUAL_UINT8(kViewAir, transitWants(kViewBoard, true, rest));
  uint16_t r2 = rest;
  TEST_ASSERT_EQUAL_UINT32(90000, transitNextMs(kViewAir, kViewBoard, true, true, 15, &rest));   // the board's wait, not 15 s
  TEST_ASSERT_EQUAL_UINT8(kViewBoard, transitWants(kViewBoard, true, rest));
  TEST_ASSERT_EQUAL_UINT32(90000, transitNextMs(kViewAir, kViewBoard, true, false, 0, &r2));     // no aircraft answer: no hurry
  TEST_ASSERT_EQUAL_UINT32(90000, transitNextMs(kViewBoard, kViewBoard, false, true, 90, &rest));   // no aircraft here (or night)
  TEST_ASSERT_EQUAL_UINT8(kViewBoard, transitWants(kViewBoard, false, rest));
  TEST_ASSERT_EQUAL_UINT32(kNextDefaultS * 1000u, transitNextMs(kViewBoard, kViewBoard, true, false, 0, &rest));
  TEST_ASSERT_EQUAL_UINT8(kViewBoard, transitWants(kViewBoard, true, rest));
  TEST_ASSERT_EQUAL_UINT32(1, transitNextMs(kViewAir, kViewBoard, true, true, 60, &rest));       // the takeover's poll as the board came up
  TEST_ASSERT_EQUAL_UINT8(kViewMap, transitWants(kViewMap, true, 90));
  TEST_ASSERT_EQUAL_UINT8(kViewAir, transitWants(kViewNone, true, 0));
  TEST_ASSERT_EQUAL_UINT8(kViewNone, transitWants(kViewNone, false, 0));
}

// A poll that ends after the face turned: its rows stay out of the other view, which asks for its own at once, after a
// failure as after a good answer.
static void poll_end_by_view() {
  TEST_ASSERT_TRUE(transitTakes(kViewBoard, kViewBoard));
  TEST_ASSERT_FALSE(transitTakes(kViewMap, kViewBoard));
  TEST_ASSERT_FALSE(transitTakes(kViewAir, kViewNone));   // the takeover's poll has no view
  TEST_ASSERT_EQUAL_UINT32(300000, transitWaitMs(kViewMap, kViewMap, true, 300));
  TEST_ASSERT_EQUAL_UINT32(kNextDefaultS * 1000u, transitWaitMs(kViewMap, kViewMap, false, 0));
  TEST_ASSERT_EQUAL_UINT32(1, transitWaitMs(kViewMap, kViewBoard, true, 300));
  TEST_ASSERT_EQUAL_UINT32(1, transitWaitMs(kViewMap, kViewBoard, false, 0));
  TEST_ASSERT_EQUAL_UINT32(1, transitWaitMs(kViewAir, kViewMap, false, 0));
}

// The core's schedule (poll_sched.h) with a relay that fails every poll after 2 s and a face that turns every 30 s, each
// time 1 s into a poll: every turn's view is asked for within 2 s, and the relay gets at most 2 requests in any 10 s.
static void failing_polls_across_turns() {
  PollSlot slot{0, 0};
  uint8_t busy = kPollNone, view = kViewMap, asked = kViewNone;
  uint32_t doneAt = 0, turnAt = 0, now = 0;
  static uint32_t at[1000];
  int n = 0;
  bool seen = true;
  auto poll = [&](uint8_t) -> uint32_t {
    if (asked == kViewNone) { asked = view; doneAt = now + 2000; if (n < 1000) at[n++] = now; if (now > turnAt) seen = true; }
    if (now < doneAt) return 0;
    uint8_t a = asked;
    asked = kViewNone;
    return transitWaitMs(a, view, false, 0);
  };
  for (now = 1000; now < 600000; now += 100) {
    if (now % 30000 == 0) { slot.waitMs = 0; }                        // a poll starts just before the turn
    if (now % 30000 == 1000 && now > 1000) {
      view = view == kViewMap ? kViewBoard : kViewMap; turnAt = now; seen = false; slot.waitMs = 0;   // load()
    }
    pollTurn(1, busy, now, false, false, [&](uint8_t) { return &slot; }, [](uint8_t) { return true; }, poll);
    if (!seen && now - turnAt > 2000) TEST_FAIL_MESSAGE("the view shown is not asked for");
  }
  TEST_ASSERT_TRUE(n < 1000);
  for (int i = 2; i < n; i++) TEST_ASSERT_TRUE(at[i] - at[i - 2] > 10000);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(pack_streams_and_checks);
  RUN_TEST(tables_load);
  RUN_TEST(goldens_parse);
  RUN_TEST(vehicles_move_departures_count);
  RUN_TEST(views_draw);
  RUN_TEST(countdown_before_the_bundle);
  RUN_TEST(deep_nesting_refused);
  RUN_TEST(aircraft_on_the_map);
  RUN_TEST(both_views_are_faces);
  RUN_TEST(six_board_stops);
  RUN_TEST(one_stop_big_rows);
  RUN_TEST(aircraft_on_the_board);
  RUN_TEST(board_polls_ask_for_aircraft_too);
  RUN_TEST(poll_end_by_view);
  RUN_TEST(failing_polls_across_turns);
  return UNITY_END();
}
