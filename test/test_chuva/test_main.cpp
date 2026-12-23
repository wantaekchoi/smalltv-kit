#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "render.h"
#include "weather.h"
#include "companion.h"
#include "screen_file.h"
#include "face_rotate.h"
#include "crc32.h"
#include "text.h"
#include "ui_tokens.h"

void setUp() {}
void tearDown() {}

// The PoC simulator's seven Chuva 12h states (the original smalltv's PoC, not in this kit):
// 2026-10-20 (Tuesday), 23.4 degrees (high 27, low 18 are ours), a dry day by default; "chuva" etc. take the 9 h rain window.
struct State { const char* name; const char* poc; uint8_t hh, mm; };
static const State kStates[7] = {
  {"seco", "21a_chuva12_seco", 14, 32},       {"chuva", "21b_chuva12_chuva", 9, 15},
  {"wifi", "21c_chuva12_wifi", 9, 32},        {"velha", "21d_chuva12_velha", 12, 32},
  {"semhora", "21e_chuva12_sem_hora", 9, 32}, {"sembarras", "21f_chuva12_sem_barras", 9, 32},
  {"semclima", "21g_chuva12_sem_clima", 9, 32},
};

static Frame stateFrame(int i, uint8_t hh, uint8_t mm) {
  static const uint8_t dry[12] = {0, 0, 0, 5, 5, 10, 10, 10, 5, 5, 0, 0};
  static const uint8_t rain[12] = {0, 0, 10, 20, 30, 40, 60, 80, 90, 70, 50, 30};
  Frame f = {};
  f.timeValid = true; f.hh = hh; f.mm = mm; f.mon = 10; f.mday = 20; f.wday = 2;
  frameWx(f).ok = true; frameWx(f).tempC10 = 234; frameWx(f).hpN = 12; frameWx(f).hpHour = hh; frameWx(f).ageMin = 0;
  frameWx(f).tmaxC10 = 270; frameWx(f).tminC10 = 180;   // not in the PoC: 27°/18° on the date line
  memcpy(frameWx(f).hp, dry, 12);
  const char* k = kStates[i].name;
  if (strcmp(k, "seco")) { memcpy(frameWx(f).hp, rain, 12); frameWx(f).hpHour = 9; frameWx(f).ageMin = 20; }
  if (!strcmp(k, "wifi")) f.wifiLost = true;
  if (!strcmp(k, "velha")) frameWx(f).ageMin = 195;
  if (!strcmp(k, "semhora")) f.timeValid = false;
  if (!strcmp(k, "sembarras")) frameWx(f).hpN = 0;
  if (!strcmp(k, "semclima")) frameWx(f).ok = false;
  return f;
}

// The PoC's Chuva 12h layout, which the built-in screen was until the forecast row moved clock, date and sentence
// up (2026-11-16): the PoC states and the pinned CRCs below are this layout without its companion, byte for byte.
// The built-in screen itself is checked against docs/screens/chuva12.json (test_screen_file) and the wasm golden.
static const char kPocLayout[] =
  "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"rainbars\",\"y\":166},{\"t\":\"status\",\"y\":0},"
  "{\"t\":\"clock\",\"x\":16,\"y\":30,\"c\":\"#F2F2F2\",\"size\":76},{\"t\":\"datetemp\",\"y\":101},"
  "{\"t\":\"rainmsg\",\"y\":132},{\"t\":\"companion\"}]}";
static Screen chuvaCompanion() {
  Screen s;
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(kPocLayout, (uint32_t)strlen(kPocLayout), &s));
  return s;
}
static Screen chuva() {
  Screen s = chuvaCompanion(), o = s;
  o.n = 0;
  for (uint8_t i = 0; i < s.n; i++) if (s.items[i].t != componentFind("companion")) o.items[o.n++] = s.items[i];
  return o;
}

static uint16_t band[kTilePx];
static void renderBands(const Screen& s, const Frame& f, Rect area, uint16_t* frame) {
  for (int16_t y = area.y; y < area.y + area.h; y += kTileRows) {
    int16_t h = (area.y + area.h - y) < kTileRows ? (int16_t)(area.y + area.h - y) : kTileRows;
    Rect b = {area.x, y, area.w, h};
    screenRender(s, f, b, band);
    for (int16_t r = 0; r < h; r++) memcpy(&frame[(y + r) * 240 + area.x], &band[r * area.w], area.w * 2);
  }
}

static uint16_t ours[240 * 240], poc[240 * 240];

static void renderState(int i) {
  renderBands(chuva(), stateFrame(i, kStates[i].hh, kStates[i].mm), {0, 0, 240, 240}, ours);
  const char* dir = getenv("GOLDEN_PNG");
  if (!dir) return;
  char path[512]; snprintf(path, sizeof path, "%s/%s.ppm", dir, kStates[i].poc);
  FILE* fp = fopen(path, "wb");
  if (!fp) return;
  fprintf(fp, "P6 240 240 255\n");
  for (int p = 0; p < 240 * 240; p++) {
    uint16_t c = ours[p];
    uint8_t rgb[3] = {(uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c & 31) << 3)};
    fwrite(rgb, 1, 3, fp);
  }
  fclose(fp);
}

// Partial updates equal a full render: every ordered pair of states one minute apart (the PoC
// simulator's "chuva12 trocas" check), then temperature-only and high/low-only changes (the centered date
// line changes width) and the bar count shrinking and growing.
static void stepEqualsWhole(const Screen& s, const Frame& fa, const Frame& fb, const char* label) {
  static uint16_t step[240 * 240], whole[240 * 240];
  renderBands(s, fa, {0, 0, 240, 240}, step);
  Rect o[8];
  uint8_t n = screenDirty(s, fa, fb, o, 8);
  for (uint8_t k = 0; k < n; k++) renderBands(s, fb, o[k], step);
  renderBands(s, fb, {0, 0, 240, 240}, whole);
  if (memcmp(step, whole, sizeof step) != 0) TEST_FAIL_MESSAGE(label);
}

void partial_equals_full_states() {
  Screen s = chuva();
  char msg[64];
  for (int a = 0; a < 7; a++)
    for (int b = 0; b < 7; b++) {
      snprintf(msg, sizeof msg, "%s -> %s", kStates[a].name, kStates[b].name);
      stepEqualsWhole(s, stateFrame(a, 9, 31), stateFrame(b, 9, 32), msg);
    }
  static const int16_t temps[3] = {230, 90, -120};
  static const int16_t maxs[3] = {270, kTempNone, -95}, mins[3] = {180, -205, kTempNone};
  static const uint8_t bars[4] = {12, 5, 1, 0};
  for (int a = 0; a < 4; a++)
    for (int b = 0; b < 4; b++) {
      if (a == b) continue;
      Frame fa = stateFrame(1, 9, 31), fb = fa;
      if (a < 3 && b < 3) {
        frameWx(fa).tempC10 = temps[a]; frameWx(fb).tempC10 = temps[b];
        snprintf(msg, sizeof msg, "temp %d -> %d", temps[a], temps[b]);
        stepEqualsWhole(s, fa, fb, msg);
        fa = fb = stateFrame(1, 9, 31);
      }
      if (a < 3 && b < 3) {
        frameWx(fa).tmaxC10 = maxs[a]; frameWx(fb).tmaxC10 = maxs[b];
        snprintf(msg, sizeof msg, "max %d -> %d", maxs[a], maxs[b]);
        stepEqualsWhole(s, fa, fb, msg);
        fa = fb = stateFrame(1, 9, 31);
        frameWx(fa).tminC10 = mins[a]; frameWx(fb).tminC10 = mins[b];
        snprintf(msg, sizeof msg, "min %d -> %d", mins[a], mins[b]);
        stepEqualsWhole(s, fa, fb, msg);
        fa = fb = stateFrame(1, 9, 31);
      }
      frameWx(fa).hpN = bars[a]; frameWx(fb).hpN = bars[b];
      snprintf(msg, sizeof msg, "bars %u -> %u", bars[a], bars[b]);
      stepEqualsWhole(s, fa, fb, msg);
    }
}

// The companion is the last item, in front of everything: it changes pixels only inside its box, and there every
// opaque sprite pixel shows (the rest is the same with and without it), in every state, pose and side; steps
// between ticks equal a full render, also when the clock's minute changes under it.
static Rect companionBox(uint32_t tick) { CompanionPlace p = companionPlace(tick); return {p.x, p.y, kCompanionPx, kCompanionPx}; }

void companion_only_in_its_box_and_partial_equals_full() {
  Screen s = chuvaCompanion(), plain = chuva(), alone = {};
  alone.bg = 0x0001; alone.n = 1; alone.items[0] = s.items[s.n - 1];   // companion on a bg no sprite pixel uses (the sprite has black ones, and the screen bg is black): which pixels are opaque
  TEST_ASSERT_TRUE(alone.items[0].t == componentFind("companion"));
  static uint16_t with[240 * 240], without[240 * 240], sprite[240 * 240];
  // the four sides' corners and their neighbours, the middles (over the clock at the top), every pose
  const uint32_t tx = kCompanionMaxX / kCompanionStepPx, ty = kCompanionMaxY / kCompanionStepPx, lap = 2 * (tx + ty);
  const uint32_t corner[5] = {0, tx, tx + ty, 2 * tx + ty, lap};
  uint32_t ticks[40]; uint8_t nt = 0;
  for (uint32_t c : corner) { ticks[nt++] = c; ticks[nt++] = c + 1; if (c) ticks[nt++] = c - 1; }
  const uint32_t more[] = {1, 2, 10, 40, tx / 2, tx + ty / 2, tx + ty + tx / 4, tx + ty + tx / 2, tx + ty + tx * 3 / 4,
                           2 * tx + ty + ty / 2, 194, 196, 198};   // 194..198: hover, jump, mouth open
  for (uint32_t m : more) ticks[nt++] = m;
  char msg[64];
  for (int st = 0; st < 9; st++)   // 7 = the widest date line, 8 = every bar at 100%
    for (uint8_t k = 0; k < nt; k++) {
      uint32_t tick = ticks[k];
      Frame f = stateFrame(st % 7, 9, 31); f.ms = tick * kCompanionTickMs;
      if (st == 7) { frameWx(f).tempC10 = -120; frameWx(f).tmaxC10 = -95; frameWx(f).tminC10 = -205; }
      if (st == 8) { for (int b = 0; b < 12; b++) frameWx(f).hp[b] = 100; frameWx(f).hpN = 12; frameWx(f).ok = true; }
      renderBands(s, f, {0, 0, 240, 240}, with);
      renderBands(plain, f, {0, 0, 240, 240}, without);
      renderBands(alone, f, {0, 0, 240, 240}, sprite);
      Rect box = companionBox(tick);
      int shown = 0;
      for (int y = 0; y < 240; y++)
        for (int x = 0; x < 240; x++) {
          bool in = x >= box.x && x < box.x + box.w && y >= box.y && y < box.y + box.h;
          uint16_t w = with[y * 240 + x];
          bool bad = in ? (sprite[y * 240 + x] != alone.bg ? w != sprite[y * 240 + x] : w != without[y * 240 + x])
                        : w != without[y * 240 + x];
          if (in && sprite[y * 240 + x] != alone.bg) shown++;
          if (bad) {
            snprintf(msg, sizeof msg, "state %d tick %u pixel %d,%d", st, (unsigned)tick, x, y);
            TEST_FAIL_MESSAGE(msg);
          }
        }
      TEST_ASSERT_TRUE_MESSAGE(shown > 300, "companion barely drawn");
      Frame g = f; g.ms = (tick + 1) * kCompanionTickMs;
      snprintf(msg, sizeof msg, "state %d tick %u -> next", st, (unsigned)tick);
      stepEqualsWhole(s, f, g, msg);
      g.mm = 32;   // the minute turns while it moves (over the clock at the top)
      stepEqualsWhole(s, f, g, msg);
    }
  // any two ticks, also far apart: one cover rect is enough
  uint32_t a = 7;
  for (int i = 0; i < 40; i++) {
    uint32_t b = a * 1103515245u + 12345u;
    Frame f = stateFrame(i % 7, 9, 31), g = f;
    f.ms = (a >> 8) * kCompanionTickMs; g.ms = (b >> 8) * kCompanionTickMs;
    snprintf(msg, sizeof msg, "ticks %u -> %u", (unsigned)(f.ms / kCompanionTickMs), (unsigned)(g.ms / kCompanionTickMs));
    stepEqualsWhole(s, f, g, msg);
    a = b;
  }
}

static const uint32_t kBar0 = 1793516400u;   // on the hour, like hourly.time[0]

// Nothing changes, nothing is redrawn; a forecast that only ages within the hour redraws nothing either.
void dirty_quiet_when_same() {
  Screen s = chuva();
  Rect o[8];
  Frame a = stateFrame(1, 9, 15), b = a;
  TEST_ASSERT_EQUAL_UINT8(0, screenDirty(s, a, b, o, 8));
  frameWx(b).ageMin = 59;   // still the same window and no stale label
  TEST_ASSERT_EQUAL_UINT8(0, screenDirty(s, a, b, o, 8));
  frameWx(b).ageMin = 60;   // window moves by an hour: bars and only bars
  TEST_ASSERT_EQUAL_UINT8(1, screenDirty(s, a, b, o, 8));
  TEST_ASSERT_EQUAL_INT16(166, o[0].y);
  a = stateFrame(0, 9, 15); b = a;   // a dry window: the sentence counts the hours, so it moves too
  frameWx(b).ageMin = 59;
  TEST_ASSERT_EQUAL_UINT8(0, screenDirty(s, a, b, o, 8));
  frameWx(b).ageMin = 60;
  TEST_ASSERT_EQUAL_UINT8(2, screenDirty(s, a, b, o, 8));
  stepEqualsWhole(s, a, b, "dry window one hour older");
  a = stateFrame(0, 9, 59);          // with the clock: the hour turning moves them, whatever ageMin says
  frameWx(a).firstUtc = kBar0; a.nowUtc = kBar0 + 3599; b = a;
  b.nowUtc = kBar0 + 3600;
  TEST_ASSERT_EQUAL_UINT8(2, screenDirty(s, a, b, o, 8));
  stepEqualsWhole(s, a, b, "the hour turned");
}

// The rainmsg item alone: exactly the string s in font fnt and colour c on bg, at row y, centred, inside the screen.
static void sentenceIs(const Frame& f, const FontU& fnt, const char* s, uint16_t c, int16_t y) {
  Screen o = chuva();
  uint8_t n = 0;
  for (uint8_t i = 0; i < o.n; i++) if (o.items[i].t == componentFind("rainmsg")) o.items[n++] = o.items[i];
  o.n = n;
  TEST_ASSERT_EQUAL_UINT8(1, o.n);
  renderBands(o, f, {0, 0, 240, 240}, ours);
  int16_t w = textWidth(fnt, s);
  TEST_ASSERT_TRUE_MESSAGE(w > 0 && w <= 240, s);
  for (auto& p : poc) p = o.bg;
  drawText(fnt, (int16_t)(120 - w / 2), (int16_t)(o.items[0].y + y), s, c, {0, 0, 240, 240}, poc);
  TEST_ASSERT_EQUAL_MEMORY_MESSAGE(poc, ours, sizeof ours, s);
}

static const uint16_t kGreen = kUiOk, kBlue = kUiAccent, kGrey = kUiMuted;

void sentence_12_hours() { sentenceIs(stateFrame(0, 9, 32), kText32, "12시간 비 없어요", kGreen, 0); }

void sentence_shrinks_with_old_forecast() {
  Frame f = stateFrame(0, 9, 32);
  frameWx(f).ageMin = 180;
  sentenceIs(f, kText32, "9시간 비 없어요", kGreen, 0);
}

void sentence_from_widest_hour() {
  Frame f = stateFrame(1, 9, 32);
  frameWx(f).hpHour = 17;   // bar 6 is hour 23
  sentenceIs(f, kText32, "23시부터 비", kBlue, 0);
}

// The clock is an hour on from the first bar, though the fetch is only 59 minutes old (09:59 to 10:58).
void sentence_follows_the_clock() {
  Frame f = stateFrame(0, 10, 58);
  frameWx(f).firstUtc = kBar0; f.nowUtc = kBar0 + 3600 + 58 * 60; frameWx(f).ageMin = 59;
  sentenceIs(f, kText32, "11시간 비 없어요", kGreen, 0);
  frameWx(f).hp[0] = 60;   // that hour is over: no "시부터 비" for it
  sentenceIs(f, kText32, "11시간 비 없어요", kGreen, 0);
}

// The count is the bars before the gap, not the bars drawn.
void sentence_stops_at_a_gap() {
  Frame f = stateFrame(0, 9, 32);
  frameWx(f).hp[3] = 255;
  sentenceIs(f, kText32, "3시간 비 없어요", kGreen, 0);
}

// The From hour's weather code is snow: "시부터 눈"; a snow code at any other hour changes nothing.
void sentence_snow_from_hour_code() {
  Frame f = stateFrame(1, 9, 32);   // bar 6 (hour 15) is the first >= 50
  frameWx(f).hc[5] = 71;
  sentenceIs(f, kText32, "15시부터 비", kBlue, 0);
  frameWx(f).hc[6] = 73;
  sentenceIs(f, kText32, "15시부터 눈", kBlue, 0);
  frameWx(f).hc[6] = 61;
  sentenceIs(f, kText32, "15시부터 비", kBlue, 0);
  frameWx(f).hc[6] = 85;   // snow showers
  sentenceIs(f, kText32, "15시부터 눈", kBlue, 0);
}

// The forecast row redraws only when a shown day changes or a day is over; partial = full.
void forecast_dirty_and_day_turn() {
  Screen s;
  const char* j = "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"forecast\",\"y\":166}]}";
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(j, (uint32_t)strlen(j), &s));
  Rect o[8];
  Frame a = stateFrame(1, 9, 15);
  static const uint8_t code[6] = {61, 3, 0, 71, 2, 95};
  frameWx(a).dN = 6; frameWx(a).dWday = 2; frameWx(a).day0Utc = kBar0 - 9 * 3600; a.nowUtc = kBar0;
  for (int i = 0; i < 6; i++) { frameWx(a).dCode[i] = code[i]; frameWx(a).dMax[i] = (int8_t)(10 - i); frameWx(a).dMin[i] = (int8_t)(-i); }
  Frame b = a;
  frameWx(b).hc[3] = 71; frameWx(b).hp[3] = 99;   // hours are not the row's business
  TEST_ASSERT_EQUAL_UINT8(0, screenDirty(s, a, b, o, 8));
  frameWx(b).dMin[5] = 7;                    // day 5 is not shown (5 columns)
  TEST_ASSERT_EQUAL_UINT8(0, screenDirty(s, a, b, o, 8));
  frameWx(b).dCode[3] = 0;
  TEST_ASSERT_EQUAL_UINT8(1, screenDirty(s, a, b, o, 8));
  TEST_ASSERT_EQUAL_INT16(166, o[0].y); TEST_ASSERT_EQUAL_INT16(56, o[0].h);
  stepEqualsWhole(s, a, b, "a day's icon changed");
  b = a; b.nowUtc = frameWx(a).day0Utc + 86400;   // midnight: the row moves on a day
  TEST_ASSERT_EQUAL_UINT8(1, screenDirty(s, a, b, o, 8));
  stepEqualsWhole(s, a, b, "midnight");
  b = a; frameWx(b).ok = false;
  TEST_ASSERT_EQUAL_UINT8(1, screenDirty(s, a, b, o, 8));
  renderBands(s, b, {0, 0, 240, 240}, ours);   // no forecast: nothing drawn
  for (int i = 0; i < 240 * 240; i++) TEST_ASSERT_EQUAL_UINT16(0, ours[i]);
}

// No bars, or the first one has no value: the same "no forecast" as wx.ok false.
void sentence_no_bars_is_no_forecast() {
  Frame f = stateFrame(0, 9, 32);
  frameWx(f).hpN = 0;
  sentenceIs(f, kText16, "예보 없음", kGrey, 8);
  f = stateFrame(0, 9, 32);
  frameWx(f).hp[0] = 255;
  sentenceIs(f, kText16, "예보 없음", kGrey, 8);
  frameWx(f).ok = false;
  sentenceIs(f, kText16, "예보 없음", kGrey, 8);
}

// Pinned after looking at the frames (GOLDEN_PNG=dir pio test -e native -f test_chuva). Repinned for the 1bpp font
// based on DOSGothic (16/32 px text, 5x clock, status at its item's y): every frame's text changed, nothing else.
// Repinned for the shared colour roles (docs/reference/design-tokens.ko.md): hour and weekday labels #6B7785 -> muted, low
// temperatures faint -> muted (text is fg or muted). wifi and semhora keep their CRC.
static const uint32_t kGolden[7] = {0xF0AEEA7Cu, 0xEE9EDF5Fu, 0x9EAE9EEAu, 0xEAF24812u, 0xAA8F1DF1u, 0xC797F8DFu, 0x76A6A35Fu};
static void golden(int i) {
  renderState(i);
  uint32_t c = crc32((const uint8_t*)ours, sizeof ours);
  printf("%s crc32=0x%08X\n", kStates[i].name, (unsigned)c);
  TEST_ASSERT_EQUAL_HEX32(kGolden[i], c);
}

#define STATE_TESTS(i, n) \
  void golden_crc_##n() { golden(i); }
STATE_TESTS(0, seco) STATE_TESTS(1, chuva) STATE_TESTS(2, wifi) STATE_TESTS(3, velha)
STATE_TESTS(4, semhora) STATE_TESTS(5, sembarras) STATE_TESTS(6, semclima)

// Light theme (Settings.theme, render.h uiTheme): the built-in weather face (kFaces[0], forecast row included) turns
// every colour role it draws to its light value and the icons to their light palette; the dark build is untouched.
static uint32_t countOf(uint16_t c) { uint32_t n = 0; for (int i = 0; i < 240 * 240; i++) n += ours[i] == c; return n; }
static void weatherFace(uint8_t theme) {
  Screen s;
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(kFaces[0].json, (uint32_t)strlen(kFaces[0].json), &s));
  Frame f = stateFrame(1, 9, 15);
  static const uint8_t code[5] = {61, 3, 0, 71, 2};   // rain, overcast, clear, snow, cloudy
  frameWx(f).dN = 5; frameWx(f).dWday = 2; frameWx(f).day0Utc = kBar0 - 9 * 3600; f.nowUtc = kBar0;
  for (int i = 0; i < 5; i++) { frameWx(f).dCode[i] = code[i]; frameWx(f).dMax[i] = (int8_t)(10 - i); frameWx(f).dMin[i] = (int8_t)(-i); }
  uiTheme(theme);
  renderBands(s, f, {0, 0, 240, 240}, ours);
  uiTheme(kThemeNone);
}
void weather_face_light_theme() {
  weatherFace(kThemeNone);   // never set: as before themes
  TEST_ASSERT_EQUAL_HEX16(kUiBg, ours[239 * 240 + 120]);
  TEST_ASSERT_TRUE(countOf(kUiMuted) > 0 && countOf(kUiFg) > 0 && countOf(0xE75D) > 0);   // 0xE75D: the dark cloud
  weatherFace(kThemeLight);
  TEST_ASSERT_EQUAL_HEX16(kUiLightBg, ours[239 * 240 + 120]);
  TEST_ASSERT_EQUAL_HEX16(kUiLightBg, ours[0]);
  TEST_ASSERT_TRUE(countOf(kUiLightFg) > 0);      // the clock and today's weekday
  TEST_ASSERT_TRUE(countOf(kUiLightMuted) > 0);   // date line, hour labels, temperatures
  TEST_ASSERT_TRUE(countOf(kUiLightAccent) > 0);  // "<H>시부터 비"
  TEST_ASSERT_TRUE(countOf(kUiLightFill) > 0);    // the rain bars over the limit
  static const uint16_t kDark[] = {kUiBg, kUiFg, kUiMuted, kUiAccent, kUiFill, kUiLine, 0xE75D};
  for (uint16_t c : kDark)
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, c == kUiLightBg ? 0 : countOf(c), "a dark colour left on the light face");
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(golden_crc_seco); RUN_TEST(golden_crc_chuva); RUN_TEST(golden_crc_wifi); RUN_TEST(golden_crc_velha);
  RUN_TEST(golden_crc_semhora); RUN_TEST(golden_crc_sembarras); RUN_TEST(golden_crc_semclima);
  RUN_TEST(partial_equals_full_states); RUN_TEST(dirty_quiet_when_same);
  RUN_TEST(companion_only_in_its_box_and_partial_equals_full);
  RUN_TEST(sentence_12_hours); RUN_TEST(sentence_shrinks_with_old_forecast); RUN_TEST(sentence_from_widest_hour);
  RUN_TEST(sentence_no_bars_is_no_forecast); RUN_TEST(sentence_follows_the_clock); RUN_TEST(sentence_stops_at_a_gap);
  RUN_TEST(sentence_snow_from_hour_code); RUN_TEST(forecast_dirty_and_day_turn);
  RUN_TEST(weather_face_light_theme);
  return UNITY_END();
}
