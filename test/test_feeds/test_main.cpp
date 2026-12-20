// The feeds feature: the device data format parser (relay/relay.py writes it) and its shared arena, "src" and "mark"
// in the screen file, and the four components (band split for every mark, colours where it matters, dirty on a new
// answer, the ticker's motion).
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "feeds.h"
#include "screen_file.h"
#include "ui_tokens.h"
#include "text.h"

void setUp() { memset(g_feeds, 0, sizeof g_feeds); }
void tearDown() {}

static const char* feed(uint8_t slot, const char* body) { return feedParse(body, (uint32_t)strlen(body), slot); }
static ScrErr parse(const char* js, Screen* s) { return screenParse(js, (uint32_t)strlen(js), s); }

void parse_full_answer() {
  TEST_ASSERT_NULL(feed(0, "k=candle\nl=BTC USD\nt=$62,016\nc=-0.8%\nu=USD\nr=61,502|63,938\nm=HI\nb=159\ng=7\n"
                           "d=00ff10\nd=0a0b\nd=01020304\nz=ignored\na=42\n"));
  const FeedSlot& f = g_feeds[0];
  TEST_ASSERT_TRUE(f.ok);
  TEST_ASSERT_EQUAL_UINT8(1, f.gen);
  TEST_ASSERT_EQUAL_UINT8(kMarkCandle, f.mark);
  TEST_ASSERT_EQUAL_UINT8(3, f.rows); TEST_ASSERT_EQUAL_UINT16(3, f.cols);
  const uint8_t r0[] = {0, 255, 16}, r1[] = {10, 11, 0}, r2[] = {1, 2, 3};   // a short row: zeros; a long one: cut
  TEST_ASSERT_EQUAL_UINT8_ARRAY(r0, feedRow(f, 0), 3);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(r1, feedRow(f, 1), 3);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(r2, feedRow(f, 2), 3);
  TEST_ASSERT_EQUAL_STRING("BTC USD", feedStr(f, kStrL)); TEST_ASSERT_EQUAL_STRING("$62,016", feedStr(f, kStrT));
  TEST_ASSERT_EQUAL_STRING("-0.8%", feedStr(f, kStrC)); TEST_ASSERT_EQUAL_STRING("USD", feedStr(f, kStrU));
  TEST_ASSERT_EQUAL_STRING("61,502|63,938", feedStr(f, kStrR)); TEST_ASSERT_EQUAL_STRING("HI", feedStr(f, kStrM));
  TEST_ASSERT_EQUAL_UINT8(160, f.base); TEST_ASSERT_EQUAL_UINT8(7, f.gw); TEST_ASSERT_EQUAL_UINT16(42, f.age);
  TEST_ASSERT_EQUAL_UINT16(9 + 8 + 8 + 6 + 4 + 14 + 3, f.len);
}

void parse_caps_and_bad_answers() {
  char body[900];
  strcpy(body, "t=123456789012345678\r\nl=가나다라마\r\nd=");
  for (int i = 0; i < 260; i++) strcat(body, "7f");
  TEST_ASSERT_NULL(feed(1, body));
  const FeedSlot& f = g_feeds[1];
  TEST_ASSERT_EQUAL_size_t(11, strlen(feedStr(f, kStrT)));
  TEST_ASSERT_EQUAL_STRING("가나다", feedStr(f, kStrL));   // 11 bytes would cut the 4th syllable: 9
  TEST_ASSERT_EQUAL_UINT16(kFeedPoints, f.cols);
  TEST_ASSERT_EQUAL_STRING("format", feed(1, "e=cold\n"));
  TEST_ASSERT_EQUAL_STRING("format", feed(1, "a=5\n"));   // an age alone is no answer
  TEST_ASSERT_EQUAL_STRING("format", feed(1, "<html>"));
  TEST_ASSERT_EQUAL_UINT16(kFeedPoints, g_feeds[1].cols);   // untouched
  TEST_ASSERT_EQUAL_UINT8(1, g_feeds[1].gen);
}

// Three slots share the arena: a new answer for one keeps the others' bytes (they move down), a too big one is refused.
void arena_shared_and_full() {
  char a[900], b[600];
  strcpy(a, "d="); for (int i = 0; i < 200; i++) strcat(a, "11");
  strcat(a, "\nd="); for (int i = 0; i < 200; i++) strcat(a, "11");
  strcpy(b, "d="); for (int i = 0; i < 200; i++) strcat(b, "22");
  TEST_ASSERT_NULL(feed(0, a));
  TEST_ASSERT_NULL(feed(1, "d=33\n"));
  TEST_ASSERT_EQUAL_STRING("full", feed(2, b));   // 406 + 6 + 7 + 206 > 512
  TEST_ASSERT_FALSE(g_feeds[2].ok);
  TEST_ASSERT_NULL(feed(0, "d=4455\n"));          // slot 0 shrinks: slot 1 moves down, then slot 2 fits
  TEST_ASSERT_EQUAL_HEX8(0x33, feedRow(g_feeds[1], 0)[0]);
  TEST_ASSERT_NULL(feed(2, b));
  TEST_ASSERT_EQUAL_HEX8(0x44, feedRow(g_feeds[0], 0)[0]); TEST_ASSERT_EQUAL_HEX8(0x55, feedRow(g_feeds[0], 0)[1]);
  TEST_ASSERT_EQUAL_HEX8(0x33, feedRow(g_feeds[1], 0)[0]);
  TEST_ASSERT_EQUAL_HEX8(0x22, feedRow(g_feeds[2], 0)[199]);
  feedClear(1);
  TEST_ASSERT_EQUAL_HEX8(0x22, feedRow(g_feeds[2], 0)[0]);
  TEST_ASSERT_EQUAL_HEX8(0x44, feedRow(g_feeds[0], 0)[0]);
}

void screen_src_and_mark() {
  Screen s;
  TEST_ASSERT_EQUAL(ScrErr::Ok, parse("{\"v\":1,\"bg\":\"#000000\",\"items\":["
      "{\"t\":\"text\",\"x\":0,\"y\":0,\"w\":120,\"h\":72,\"src\":\"btc\"},"
      "{\"t\":\"series\",\"x\":0,\"y\":80,\"w\":240,\"h\":60,\"src\":\"usd-krw\",\"mark\":\"candle\",\"c\":\"#FF0000\"},"
      "{\"t\":\"radial\",\"x\":0,\"y\":150,\"w\":60,\"h\":60,\"src\":\"btc\",\"mark\":\"pie\"},"
      "{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\"}]}", &s));
  TEST_ASSERT_EQUAL_STRING("btc", s.src[0]); TEST_ASSERT_EQUAL_STRING("usd-krw", s.src[1]); TEST_ASSERT_EQUAL_STRING("", s.src[2]);
  TEST_ASSERT_EQUAL_UINT8(1, s.items[0].src); TEST_ASSERT_EQUAL_UINT8(2, s.items[1].src);
  TEST_ASSERT_EQUAL_UINT8(1, s.items[2].src); TEST_ASSERT_EQUAL_UINT8(0, s.items[3].src);
  TEST_ASSERT_EQUAL_UINT8(88, s.items[0].size);   // no mark: the answer's k=
  TEST_ASSERT_EQUAL_UINT8(kMarkCandle, s.items[1].size);
  TEST_ASSERT_EQUAL_UINT8(kMarkPie, s.items[2].size);
}

void screen_src_and_mark_errors() {
  Screen s;
  memset(&s, 0x5A, sizeof s);
  const char* four = "{\"v\":1,\"bg\":\"#000000\",\"items\":["
      "{\"t\":\"radial\",\"x\":0,\"y\":0,\"w\":9,\"h\":9,\"src\":\"a\"},{\"t\":\"radial\",\"x\":0,\"y\":0,\"w\":9,\"h\":9,\"src\":\"b\"},"
      "{\"t\":\"radial\",\"x\":0,\"y\":0,\"w\":9,\"h\":9,\"src\":\"c\"},{\"t\":\"radial\",\"x\":0,\"y\":0,\"w\":9,\"h\":9,\"src\":\"d\"}]}";
  TEST_ASSERT_EQUAL(ScrErr::TooMany, parse(four, &s));
  TEST_ASSERT_EQUAL_HEX8(0x5A, s.n);   // untouched on failure
  const char* bad[] = {
    "{\"t\":\"radial\",\"x\":0,\"y\":0,\"w\":9,\"h\":9,\"src\":\"Bad\"}",
    "{\"t\":\"radial\",\"x\":0,\"y\":0,\"w\":9,\"h\":9,\"src\":\"twelve-chars\"}",
    "{\"t\":\"radial\",\"x\":0,\"y\":0,\"w\":9,\"h\":9}",                                   // src needed
    "{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\",\"src\":\"a\"}",
    "{\"t\":\"radial\",\"x\":0,\"y\":0,\"w\":9,\"h\":9,\"src\":1}",
    "{\"t\":\"radial\",\"x\":0,\"y\":0,\"w\":9,\"h\":9,\"src\":\"a\",\"mark\":\"line\"}",    // another component's mark
    "{\"t\":\"series\",\"x\":0,\"y\":0,\"w\":9,\"h\":9,\"src\":\"a\",\"mark\":\"lines\"}",
    "{\"t\":\"series\",\"x\":0,\"y\":0,\"w\":9,\"h\":9,\"src\":\"a\",\"mark\":3}",
    "{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\",\"mark\":\"line\"}",
  };
  char js[300];
  for (const char* it : bad) {
    snprintf(js, sizeof js, "{\"v\":1,\"bg\":\"#000000\",\"items\":[%s]}", it);
    TEST_ASSERT_EQUAL_MESSAGE(ScrErr::Field, parse(js, &s), it);
  }
}

// Every mark in a band split and a partial redraw: the same pixels as one full draw.
static uint16_t g_full[240 * 240], g_band[240 * 16], g_part[60 * 30];
static const char* kFeedA = "l=BTC USD\nt=$62,016\nc=-0.8%\nu=USD\nr=61,502|63,938\nb=80\nm=A;1|B;2|C;3\n"
                            "d=2a44422d362c424c4c4d55535960625e5e645b5c5f604b3e33\nd=10203040506070809000a0b0c0d0e0f0ff\n"
                            "d=0010203040506070809000a0b0c0d0e0\nd=2030405060708090a0b0c0d0e0f0ff0\n";
static const char* kFeedB = "l=PM2.5\nt=17\ng=7\nd=3a5f80c0ff2010\n";

static void checkSplit(const char* items) {
  char js[1200];
  snprintf(js, sizeof js, "{\"v\":1,\"bg\":\"#101820\",\"items\":[%s]}", items);
  Screen s;
  TEST_ASSERT_EQUAL_MESSAGE(ScrErr::Ok, parse(js, &s), items);
  TEST_ASSERT_NULL(feed(0, kFeedA)); TEST_ASSERT_NULL(feed(1, kFeedB));
  Frame f{};
  f.ms = 1234;
  screenRender(s, f, {0, 0, 240, 240}, g_full);
  for (int16_t y = 0; y < 240; y += 16) {
    screenRender(s, f, {0, y, 240, 16}, g_band);
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(g_full + y * 240, g_band, sizeof g_band, items);
  }
  for (int16_t py = 0; py < 240; py += 30)
    for (int16_t px = 0; px < 240; px += 60) {
      screenRender(s, f, {px, py, 60, 30}, g_part);
      for (int y = 0; y < 30; y++) TEST_ASSERT_EQUAL_MEMORY_MESSAGE(g_full + (py + y) * 240 + px, g_part + y * 60, 60 * 2, items);
    }
}

void render_every_mark_band_split() {
  const char* marks[] = {"line", "area", "step", "bar", "dot", "candle"};
  char it[600];
  for (const char* m : marks) {
    snprintf(it, sizeof it, "{\"t\":\"series\",\"x\":5,\"y\":7,\"w\":229,\"h\":101,\"src\":\"a\",\"mark\":\"%s\"},"
                            "{\"t\":\"series\",\"x\":0,\"y\":120,\"w\":61,\"h\":50,\"src\":\"b\",\"mark\":\"%s\"}", m, m);
    checkSplit(it);
  }
  checkSplit("{\"t\":\"grid\",\"x\":3,\"y\":5,\"w\":200,\"h\":90,\"src\":\"b\"},{\"t\":\"grid\",\"x\":3,\"y\":100,\"w\":230,\"h\":20,\"src\":\"a\"}");
  const char* rm[] = {"gauge", "ring", "donut", "pie"};
  for (const char* m : rm) {
    snprintf(it, sizeof it, "{\"t\":\"radial\",\"x\":10,\"y\":10,\"w\":101,\"h\":77,\"src\":\"b\",\"mark\":\"%s\"},"
                            "{\"t\":\"radial\",\"x\":120,\"y\":100,\"w\":110,\"h\":110,\"src\":\"a\",\"mark\":\"%s\"}", m, m);
    checkSplit(it);
  }
  checkSplit("{\"t\":\"text\",\"x\":8,\"y\":4,\"w\":150,\"h\":72,\"src\":\"a\",\"mark\":\"big\"},"
             "{\"t\":\"text\",\"x\":0,\"y\":100,\"w\":240,\"h\":20,\"src\":\"a\",\"mark\":\"ticker\"},"
             "{\"t\":\"text\",\"x\":20,\"y\":130,\"w\":200,\"h\":100,\"src\":\"a\",\"mark\":\"table\"}");
}

static uint16_t px(int x, int y) { return g_full[y * 240 + x]; }
static void renderOne(const char* item) {
  char js[400];
  snprintf(js, sizeof js, "{\"v\":1,\"bg\":\"#101820\",\"items\":[%s]}", item);
  Screen s;
  TEST_ASSERT_EQUAL_MESSAGE(ScrErr::Ok, parse(js, &s), item);
  Frame f{};
  screenRender(s, f, {0, 0, 240, 240}, g_full);
}
static const uint16_t kBg = kUiRaised, kAcc = kUiAccent, kTrk = kUiLine, kUpC = kUiOk, kDownC = kUiErr;

void render_colours_where_it_matters() {
  // candle: bucket 0 open 0x40 close 0x80 (up, green), bucket 1 open 0x80 close 0x20 (down, red)
  TEST_ASSERT_NULL(feed(0, "d=4080\nd=f0f0\nd=1010\nd=8020\n"));
  renderOne("{\"t\":\"series\",\"x\":0,\"y\":0,\"w\":40,\"h\":100,\"src\":\"a\",\"mark\":\"candle\"}");
  TEST_ASSERT_EQUAL_HEX16(kUpC, px(5, 60)); TEST_ASSERT_EQUAL_HEX16(kDownC, px(25, 60));
  TEST_ASSERT_EQUAL_HEX16(kUpC, px(9, 10));     // the wick, above the body
  TEST_ASSERT_EQUAL_HEX16(kBg, px(3, 10));      // beside the wick
  // gauge: centre (50, 50), radius 50 (h 68: 18 px under the centre for the label), 25% filled from the left
  TEST_ASSERT_NULL(feed(0, "d=40\n"));
  renderOne("{\"t\":\"radial\",\"x\":0,\"y\":0,\"w\":100,\"h\":68,\"src\":\"a\",\"mark\":\"gauge\"}");
  TEST_ASSERT_EQUAL_HEX16(kAcc, px(8, 46)); TEST_ASSERT_EQUAL_HEX16(kTrk, px(92, 46)); TEST_ASSERT_EQUAL_HEX16(kTrk, px(50, 4));
  // a short gauge (docs/screens/feeds.json: 76 x 48) keeps its whole label row inside the box: muted pixels on the
  // label's last rows, none clipped away (the radius leaves 18 px under the centre)
  TEST_ASSERT_NULL(feed(0, "l=PM2.5\nt=17\nd=40\n"));
  renderOne("{\"t\":\"radial\",\"x\":0,\"y\":0,\"w\":76,\"h\":48,\"src\":\"a\",\"mark\":\"gauge\"}");
  static uint16_t lab[240 * 16];
  int whole = 0, shown = 0;
  for (auto& p : lab) p = 0;
  drawText(kText16, 0, 0, "PM2.5", kUiMuted, {0, 0, 240, 16}, lab);
  for (auto p : lab) whole += p == kUiMuted;
  for (int i = 0; i < 240 * 240; i++) shown += g_full[i] == kUiMuted;
  TEST_ASSERT_EQUAL_INT_MESSAGE(whole, shown, "every pixel of the gauge's label drawn inside its box");
  TEST_ASSERT_NULL(feed(0, "d=40\n"));
  // ring: 25% from the top, clockwise: the right edge is filled, the left is not
  renderOne("{\"t\":\"radial\",\"x\":0,\"y\":0,\"w\":100,\"h\":100,\"src\":\"a\",\"mark\":\"ring\"}");
  TEST_ASSERT_EQUAL_HEX16(kAcc, px(70, 6)); TEST_ASSERT_EQUAL_HEX16(kTrk, px(30, 6)); TEST_ASSERT_EQUAL_HEX16(kTrk, px(50, 95));
  // pie: three equal slices: top right c, bottom the second colour, top left the third
  TEST_ASSERT_NULL(feed(0, "d=555555\n"));
  renderOne("{\"t\":\"radial\",\"x\":0,\"y\":0,\"w\":100,\"h\":100,\"src\":\"a\",\"mark\":\"pie\"}");
  TEST_ASSERT_EQUAL_HEX16(kAcc, px(70, 20)); TEST_ASSERT_EQUAL_HEX16(0xF5C9, px(50, 85)); TEST_ASSERT_EQUAL_HEX16(kUpC, px(25, 30));
  // grid: 3 columns, 2 rows; a 0 cell is dark, 255 the full colour
  TEST_ASSERT_NULL(feed(0, "g=3\nd=00ff00008000\n"));
  renderOne("{\"t\":\"grid\",\"x\":0,\"y\":0,\"w\":30,\"h\":20,\"src\":\"a\",\"c\":\"#FFFFFF\"}");
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, px(15, 5)); TEST_ASSERT_TRUE(px(5, 5) != 0xFFFF && px(5, 5) != kBg);
  TEST_ASSERT_TRUE(px(15, 15) != 0xFFFF && px(15, 15) != px(5, 15));
}

void render_without_answer_shows_base_line_only() {
  renderOne("{\"t\":\"series\",\"x\":8,\"y\":84,\"w\":224,\"h\":60,\"src\":\"a\"}");
  int lit = 0;
  for (int y = 84; y < 143; y++) for (int x = 8; x < 232; x++) lit += px(x, y) != kBg;
  TEST_ASSERT_EQUAL_INT(0, lit);
  TEST_ASSERT_TRUE(px(100, 143) != kBg);
}

void dirty_on_new_answer_and_ticker_motion() {
  Screen s;
  TEST_ASSERT_EQUAL(ScrErr::Ok, parse("{\"v\":1,\"bg\":\"#101820\",\"items\":["
      "{\"t\":\"series\",\"x\":8,\"y\":152,\"w\":224,\"h\":50,\"src\":\"a\"},"
      "{\"t\":\"text\",\"x\":0,\"y\":10,\"w\":240,\"h\":60,\"src\":\"b\"},"
      "{\"t\":\"text\",\"x\":0,\"y\":214,\"w\":240,\"h\":16,\"src\":\"b\",\"mark\":\"ticker\"}]}", &s));
  TEST_ASSERT_NULL(feed(0, kFeedA)); TEST_ASSERT_NULL(feed(1, kFeedB));
  Frame a{}, b{};
  for (int i = 0; i < kSrcMax; i++) frameFeeds(a)[i] = frameFeeds(b)[i] = g_feeds[i].gen;
  a.ms = b.ms = 1000;
  Rect r[8];
  TEST_ASSERT_EQUAL_UINT8(0, screenDirty(s, a, b, r, 8));
  frameFeeds(b)[0]++;   // a: the series only
  TEST_ASSERT_EQUAL_UINT8(1, screenDirty(s, a, b, r, 8));
  TEST_ASSERT_EQUAL_INT16(152, r[0].y);
  frameFeeds(b)[0]--;
  b.ms = 1050;          // a ticker step: the ticker only, not the big text on the same slot
  TEST_ASSERT_EQUAL_UINT8(1, screenDirty(s, a, b, r, 8));
  TEST_ASSERT_EQUAL_INT16(214, r[0].y);
  static uint16_t t1[240 * 16], t2[240 * 16];
  screenRender(s, a, {0, 214, 240, 16}, t1);
  screenRender(s, b, {0, 214, 240, 16}, t2);
  TEST_ASSERT_TRUE(memcmp(t1, t2, sizeof t1) != 0);   // it moved
}

// The chart face (docs/screens/feeds.json: bg raised, an ok-coloured series) is a themed screen: light at noon in auto.
void feeds_face_follows_the_theme() {
  static char b[kScreenMax];
  FILE* fp = fopen("docs/screens/feeds.json", "rb");
  TEST_ASSERT_NOT_NULL(fp);
  uint32_t n = (uint32_t)fread(b, 1, sizeof b, fp); fclose(fp);
  Screen s;
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(b, n, &s));
  static uint16_t px[240 * 240];
  Frame f = {}; f.timeValid = true; f.hh = 12;
  uiTheme(kThemeAuto);
  screenRender(s, f, {0, 0, 240, 240}, px);
  TEST_ASSERT_EQUAL_HEX16(kUiLightRaised, px[239 * 240]);
  f.hh = 0;
  screenRender(s, f, {0, 0, 240, 240}, px);
  TEST_ASSERT_EQUAL_HEX16(kUiRaised, px[239 * 240]);
  uiTheme(kThemeNone);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(feeds_face_follows_the_theme);
  RUN_TEST(parse_full_answer); RUN_TEST(parse_caps_and_bad_answers); RUN_TEST(arena_shared_and_full);
  RUN_TEST(screen_src_and_mark); RUN_TEST(screen_src_and_mark_errors);
  RUN_TEST(render_every_mark_band_split); RUN_TEST(render_colours_where_it_matters);
  RUN_TEST(render_without_answer_shows_base_line_only); RUN_TEST(dirty_on_new_answer_and_ticker_motion);
  return UNITY_END();
}
