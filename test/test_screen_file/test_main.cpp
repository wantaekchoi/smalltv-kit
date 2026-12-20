#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include "screen_file.h"
#include "companion.h"
#include "face_rotate.h"
#include "jelly.h"

void setUp() {}
void tearDown() {}

static ScrErr parse(const char* s) { Screen o; memset(&o, 0, sizeof o); return screenParse(s, (uint32_t)strlen(s), &o); }

// One-item screens; %s is the item object.
// A built-in face's screen file (face_rotate.h kFaces), by name.
static const char* faceJson(const char* name) {
  for (uint8_t i = 0; i < faceCount(); i++) if (!strcmp(kFaces[i].name, name)) return kFaces[i].json;
  TEST_FAIL_MESSAGE("no such face");
  return "";
}
static ScrErr parseItem1(const char* item) {
  char b[400];
  snprintf(b, sizeof b, "{\"v\":1,\"bg\":\"#000000\",\"items\":[%s]}", item);
  return parse(b);
}

static uint32_t readDoc(const char* path, char* b, uint32_t cap) {
  FILE* f = fopen(path, "rb");
  TEST_ASSERT_NOT_NULL_MESSAGE(f, path);
  uint32_t n = (uint32_t)fread(b, 1, cap, f); fclose(f);
  return n;
}

// The built-in screen is Chuva 12h (plan Ruling 6): boxes come from the component, not the file.
void parse_chuva_default_ok() {
  Screen s;
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(kScreenDefault, (uint32_t)strlen(kScreenDefault), &s));
  TEST_ASSERT_EQUAL_UINT8(7, s.n);
  TEST_ASSERT_EQUAL_HEX16(0x0000, s.bg);   // #000000: true black, no navy tint
  const uint8_t t[7] = {componentFind("rainbars"), componentFind("status"), componentFind("clock"), componentFind("datetemp"), componentFind("rainmsg"), componentFind("forecast"), componentFind("companion")};
  for (int i = 0; i < s.n; i++) TEST_ASSERT_TRUE(s.items[i].t == t[i]);
  const Item& fc = s.items[5];   // right above the bars' box
  TEST_ASSERT_EQUAL_INT16(110, fc.y); TEST_ASSERT_EQUAL_INT16(56, fc.h);
  const Item& c = s.items[2];
  TEST_ASSERT_EQUAL_UINT8(76, c.size);
  TEST_ASSERT_EQUAL_INT16(4 * kFontClock76.cell + kFontClock76.g[10].w, c.w);
  TEST_ASSERT_EQUAL_INT16(kFontClock76.h, c.h);
  TEST_ASSERT_EQUAL_HEX16(0xF79E, c.c);    // #F2F2F2
  const Item& st = s.items[1];
  TEST_ASSERT_EQUAL_INT16(100, st.x); TEST_ASSERT_EQUAL_INT16(140, st.w); TEST_ASSERT_EQUAL_INT16(16, st.h);
  const Item& b = s.items[0];
  TEST_ASSERT_EQUAL_INT16(0, b.x); TEST_ASSERT_EQUAL_INT16(166, b.y); TEST_ASSERT_EQUAL_INT16(240, b.w); TEST_ASSERT_EQUAL_INT16(64, b.h);
}
void parse_companion() {
  Screen s;
  const char* j = "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"companion\"}]}";
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(j, (uint32_t)strlen(j), &s));
  TEST_ASSERT_EQUAL_UINT8(1, s.n);
  TEST_ASSERT_TRUE(s.items[0].t == componentFind("companion"));
  TEST_ASSERT_EQUAL_INT16(kCompanionPx, s.items[0].w); TEST_ASSERT_EQUAL_INT16(kCompanionPx, s.items[0].h);   // box at tick 0
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"companion\",\"x\":0,\"y\":0}"));   // time places it
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"companion\",\"y\":0}"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"companion\",\"w\":56}"));             // fixed size
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"companion\"},{\"t\":\"companion\"}"));     // at most once
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"tomato\"},{\"t\":\"companion\"}"));        // the old name is the same item
  const char* o = "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"tomato\"}]}";   // a screen file from before the rename
  Screen t;
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(o, (uint32_t)strlen(o), &t));
  TEST_ASSERT_EQUAL_UINT8(1, t.n);
  if (t.n) TEST_ASSERT_TRUE(t.items[0].t == componentFind("companion"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"datetemp\",\"x\":0,\"y\":0}"));    // others still take y only
}
void parse_forecast() {
  Screen s;
  const char* j = "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"forecast\",\"y\":166},{\"t\":\"jelly\"}]}";
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(j, (uint32_t)strlen(j), &s));
  TEST_ASSERT_TRUE(s.items[0].t == componentFind("forecast"));
  TEST_ASSERT_EQUAL_INT16(0, s.items[0].x); TEST_ASSERT_EQUAL_INT16(240, s.items[0].w); TEST_ASSERT_EQUAL_INT16(56, s.items[0].h);
  TEST_ASSERT_EQUAL(ScrErr::Ok, parseItem1("{\"t\":\"forecast\",\"y\":184}"));        // 184 + 56 = 240
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"forecast\",\"y\":185}"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"forecast\"}"));                 // y only
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"forecast\",\"y\":0,\"x\":0}"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"forecast\",\"y\":0},{\"t\":\"forecast\",\"y\":100}"));   // at most once
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"jelly\"},{\"t\":\"jelly\"}"));   // the last type's once-bit still counts
}
void parse_jelly() {
  Screen s;
  char b[4096];
  uint32_t n = readDoc("docs/screens/jelly.json", b, sizeof b);
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(b, n, &s));
  TEST_ASSERT_TRUE(s.items[0].t == componentFind("jelly"));
  TEST_ASSERT_EQUAL_INT16(0, s.items[0].y); TEST_ASSERT_EQUAL_INT16(240, s.items[0].w); TEST_ASSERT_EQUAL_INT16(kJellyBoxH, s.items[0].h);
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"jelly\",\"y\":0}"));            // time places it
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"jelly\"},{\"t\":\"jelly\"}"));   // at most once
  TEST_ASSERT_EQUAL(ScrErr::Ok, parseItem1("{\"t\":\"jelly\"},{\"t\":\"companion\"}"));
}
void default_matches_doc() {
  char b[4096];
  uint32_t n = readDoc("docs/screens/chuva12.json", b, sizeof b);
  TEST_ASSERT_EQUAL_UINT32(strlen(kScreenDefault), n);
  TEST_ASSERT_EQUAL_MEMORY(kScreenDefault, b, n);
}
// The page sends faceJson("clock") as the clock face (T5 Ruling 3).
void clock_face_matches_doc() {
  char b[4096];
  uint32_t n = readDoc("docs/screens/clock.json", b, sizeof b);
  TEST_ASSERT_EQUAL_UINT32(strlen(faceJson("clock")), n);
  TEST_ASSERT_EQUAL_MEMORY(faceJson("clock"), b, n);
}
void jelly_face_matches_doc() {
  char b[4096];
  uint32_t n = readDoc("docs/screens/jelly.json", b, sizeof b);
  TEST_ASSERT_EQUAL_UINT32(strlen(faceJson("jelly")), n);
  TEST_ASSERT_EQUAL_MEMORY(faceJson("jelly"), b, n);
}
// The T2 big clock stays as a document (PUT it to get it back).
void parse_clock_doc_ok() {
  char b[4096];
  uint32_t n = readDoc("docs/screens/clock.json", b, sizeof b);
  Screen s;
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(b, n, &s));
  TEST_ASSERT_EQUAL_UINT8(1, s.n);   // the clock only (the grey rule under it is gone)
  TEST_ASSERT_TRUE(s.items[0].t == componentFind("clock"));
  TEST_ASSERT_EQUAL_UINT8(88, s.items[0].size);
  TEST_ASSERT_EQUAL_INT16(4 * kFontClock88.cell + kFontClock88.g[10].w, s.items[0].w);
  TEST_ASSERT_EQUAL_INT16(kFontClock88.h, s.items[0].h);
}
void parse_rejects_clock_size_bad() {
  TEST_ASSERT_EQUAL(ScrErr::Ok, parseItem1("{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\",\"size\":88}"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\",\"size\":80}"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\",\"size\":\"76\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\",\"size\":76,\"size\":76}"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\",\"size\":76}"));
  // The smaller clock is 45 px high: y 195 fits, 196 does not.
  TEST_ASSERT_EQUAL(ScrErr::Ok, parseItem1("{\"t\":\"clock\",\"x\":0,\"y\":195,\"c\":\"#FFFFFF\",\"size\":76}"));
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"clock\",\"x\":0,\"y\":196,\"c\":\"#FFFFFF\",\"size\":76}"));
}
void parse_rejects_bars_offscreen() {
  TEST_ASSERT_EQUAL(ScrErr::Ok, parseItem1("{\"t\":\"rainbars\",\"y\":176}"));       // 176 + 64 = 240
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"rainbars\",\"y\":177}"));
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"status\",\"y\":225}"));      // 225 + 16 > 240
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"rainmsg\",\"y\":-1}"));
  TEST_ASSERT_EQUAL(ScrErr::Ok, parseItem1("{\"t\":\"datetemp\",\"y\":224}"));       // 224 + 16 = 240
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"datetemp\",\"y\":225}"));
}
// The Chuva components take y only, and each appears at most once.
void parse_rejects_chuva_fields_and_twice() {
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"status\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"status\",\"y\":0,\"x\":0}"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"rainmsg\",\"y\":0,\"c\":\"#FFFFFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"rainbars\",\"y\":0},{\"t\":\"rainbars\",\"y\":100}"));
  TEST_ASSERT_EQUAL(ScrErr::Ok, parseItem1("{\"t\":\"rainbars\",\"y\":0},{\"t\":\"rainmsg\",\"y\":100},{\"t\":\"datetemp\",\"y\":130},{\"t\":\"status\",\"y\":160}"));
  TEST_ASSERT_EQUAL(ScrErr::Ok, parseItem1("{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\"},{\"t\":\"clock\",\"x\":0,\"y\":100,\"c\":\"#FFFFFF\"}"));
}
void parse_key_order_free() {
  TEST_ASSERT_EQUAL(ScrErr::Ok, parse(" {\"items\":[{\"c\":\"#ff0000\",\"h\":5,\"w\":6,\"y\":1,\"x\":2,\"t\":\"rect\"}],\"bg\":\"#00FF00\",\"v\":1} "));
}
void parse_accepts_16_items() {
  char b[2048]; int n = snprintf(b, sizeof b, "{\"v\":1,\"bg\":\"#000000\",\"items\":[");
  for (int i = 0; i < 16; i++) n += snprintf(b + n, sizeof b - n, "%s{\"t\":\"rect\",\"x\":0,\"y\":%d,\"w\":10,\"h\":10,\"c\":\"#FFFFFF\"}", i ? "," : "", i * 10);
  n += snprintf(b + n, sizeof b - n, "]}");
  Screen s;
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(b, (uint32_t)n, &s));
  TEST_ASSERT_EQUAL_UINT8(16, s.n);
  TEST_ASSERT_EQUAL_INT16(150, s.items[15].y);
}
void parse_rejects_too_big() {
  static char b[kScreenMax + 2];
  memset(b, ' ', sizeof b);
  memcpy(b, kScreenDefault, strlen(kScreenDefault));
  Screen s;
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(b, kScreenMax, &s));       // 2048 B, trailing blanks: fine
  TEST_ASSERT_EQUAL(ScrErr::TooBig, screenParse(b, kScreenMax + 1, &s));
}
void parse_rejects_syntax() {
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parse("{\"v\":1,"));
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parse(""));
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parse("[]"));
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parse("{} {}"));
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parse("x{\"v\":1}"));
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parse("{v:1}"));
}
void parse_rejects_version() {
  TEST_ASSERT_EQUAL(ScrErr::Version, parse("{\"v\":2,\"bg\":\"#000000\",\"items\":[]}"));
  TEST_ASSERT_EQUAL(ScrErr::Version, parse("{\"v\":0,\"bg\":\"#000000\",\"items\":[]}"));
}
void parse_rejects_17_items() {
  char b[2048]; int n = snprintf(b, sizeof b, "{\"v\":1,\"bg\":\"#000000\",\"items\":[");
  for (int i = 0; i < 17; i++) n += snprintf(b + n, sizeof b - n, "%s{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\"}", i ? "," : "");
  n += snprintf(b + n, sizeof b - n, "]}");
  TEST_ASSERT_EQUAL(ScrErr::TooMany, parse(b));
  // 17 small items stay under the token cap, so the item count itself must reject.
  n = snprintf(b, sizeof b, "{\"v\":1,\"bg\":\"#000000\",\"items\":[");
  for (int i = 0; i < 17; i++) n += snprintf(b + n, sizeof b - n, "%s{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\"}", i ? "," : "");
  n += snprintf(b + n, sizeof b - n, "]}");
  TEST_ASSERT_EQUAL(ScrErr::TooMany, parse(b));
}
// A clock without h12 inherits the system setting at draw time; true/false are its own.
void parse_clock_h12_three_states() {
  Screen s;
  const char* f[3] = {"{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\"}]}",
                      "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\",\"h12\":true}]}",
                      "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\",\"h12\":false}]}"};
  const uint8_t want[3] = {kH12Inherit, kH12On, kH12Off};
  for (int i = 0; i < 3; i++) {
    TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(f[i], (uint32_t)strlen(f[i]), &s));
    TEST_ASSERT_EQUAL_UINT8(want[i], s.items[0].h12);
  }
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(faceJson("clock"), (uint32_t)strlen(faceJson("clock")), &s));
  TEST_ASSERT_EQUAL_UINT8(kH12Inherit, s.items[0].h12);   // the built-in clock face follows the system
}
// Layouts (screen_file.h): a slot places the item as the x, y file would; the face's h12 and c are its items' defaults.
static const char kBandsXY[] = "{\"v\":1,\"bg\":\"#101820\",\"items\":[{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":240,\"h\":32,\"c\":\"#203040\"},"
  "{\"t\":\"datetemp\",\"y\":8},{\"t\":\"clock\",\"x\":12,\"y\":88,\"c\":\"#F2F2F2\",\"h12\":true},{\"t\":\"rect\",\"x\":20,\"y\":212,\"w\":200,\"h\":4,\"c\":\"#3D8BFD\"}]}";
void layout_slots_parse_as_xy() {
  char b[kScreenMax];
  uint32_t n = readDoc("test/data/layout_bands.json", b, sizeof b);
  Screen a, x;
  memset(&a, 0, sizeof a); memset(&x, 0, sizeof x);
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(b, n, &a));
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(kBandsXY, (uint32_t)strlen(kBandsXY), &x));
  TEST_ASSERT_EQUAL_UINT8(4, a.n);
  TEST_ASSERT_EQUAL_HEX16(x.bg, a.bg);
  TEST_ASSERT_EQUAL_MEMORY(x.items, a.items, sizeof(Item) * 4);   // Item has no padding (render.h static_assert)
  // Key order is free: the layout after the items still places them.
  const char* late = "{\"items\":[{\"t\":\"clock\",\"slot\":\"bottom\",\"c\":\"#FFFFFF\",\"size\":76}],\"v\":1,\"bg\":\"#000000\",\"layout\":\"halves\"}";
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(late, (uint32_t)strlen(late), &a));
  TEST_ASSERT_EQUAL_INT16(30, a.items[0].x);         // 180 px wide in 240
  TEST_ASSERT_EQUAL_INT16(115 + 35, a.items[0].y);   // 45 px high in 115 (integer halves)
}
void layout_every_slot_takes_a_rect() {
  for (uint8_t l = 0; l < kLayoutsN; l++)
    for (uint8_t q = 0; q < kLayouts[l].n; q++) {
      char b[200];
      snprintf(b, sizeof b, "{\"v\":1,\"bg\":\"#000000\",\"layout\":\"%s\",\"items\":[{\"t\":\"rect\",\"slot\":\"%s\",\"c\":\"#FFFFFF\"}]}",
               kLayouts[l].name, kLayouts[l].slot[q].name);
      Screen s;
      TEST_ASSERT_EQUAL_MESSAGE(ScrErr::Ok, screenParse(b, (uint32_t)strlen(b), &s), b);
      const Rect& r = kLayouts[l].slot[q].r;
      TEST_ASSERT_EQUAL_INT16(r.x, s.items[0].x); TEST_ASSERT_EQUAL_INT16(r.y, s.items[0].y);
      TEST_ASSERT_EQUAL_INT16(r.w, s.items[0].w); TEST_ASSERT_EQUAL_INT16(r.h, s.items[0].h);
    }
}
// What must be read stays in the rows that stay readable (render.h kSafeH); only a picture runs on, to kPaintH. Every
// built-in face, every docs/screens file and every layout slot (a slot holds whatever item takes it).
static void readableAbove(const char* json, uint32_t n, const char* what) {
  static const char* const kPictures[] = {"rect", "picture", "jelly", "fish", "birds", "ridges", "aurora", "lenia", "sand", "fire"};
  Screen s;
  TEST_ASSERT_EQUAL_MESSAGE(ScrErr::Ok, screenParse(json, n, &s), what);
  for (uint8_t i = 0; i < s.n; i++) {
    Rect b = componentBox(s.items[i]);
    const char* name = componentAt(s.items[i].t).name;
    bool pic = false;
    for (const char* q : kPictures) pic |= !strcmp(q, name);
    char m[96];
    snprintf(m, sizeof m, "%s: %s ends at row %d", what, name, b.y + b.h);
    TEST_ASSERT_TRUE_MESSAGE(b.y + b.h <= (pic ? kPaintH : kSafeH), m);
  }
}
// The same in both themes, by the pixels: every built-in face drawn dark and light (render.h uiTheme) at noon and at
// midnight, with and without the items that are not pictures, leaves rows kSafeH.. the same: nothing to read there.
static uint16_t g_full[240 * 240], g_pics[240 * 240];
static void readableRowsInBothThemes(const char* json, const char* what) {
  static const char* const kPictures[] = {"rect", "picture", "jelly", "fish", "birds", "ridges", "aurora", "lenia", "sand", "fire"};
  Screen s, p;
  TEST_ASSERT_EQUAL_MESSAGE(ScrErr::Ok, screenParse(json, (uint32_t)strlen(json), &s), what);
  p = s; p.n = 0;
  for (uint8_t i = 0; i < s.n; i++)
    for (const char* q : kPictures) if (!strcmp(q, componentAt(s.items[i].t).name)) p.items[p.n++] = s.items[i];
  for (uint8_t th = kThemeDark; th <= kThemeLight; th++)
    for (uint8_t hh = 0; hh <= 12; hh += 12) {
      uiTheme(th);
      Frame f = {}; f.timeValid = true; f.hh = hh; f.mon = 3; f.mday = 20; f.ms = 3779000;
      screenRender(s, f, {0, 0, 240, 240}, g_full);
      screenRender(p, f, {0, 0, 240, 240}, g_pics);
      char m[96];
      snprintf(m, sizeof m, "%s theme %u %02u:00: ink below row %d", what, th, hh, kSafeH);
      TEST_ASSERT_EQUAL_MEMORY_MESSAGE(g_full + kSafeH * 240, g_pics + kSafeH * 240, (240 - kSafeH) * 240 * 2, m);
    }
  uiTheme(kThemeNone);
}
void readable_items_stay_in_the_whole_rows() {
  for (uint8_t i = 0; i < faceCount(); i++) readableRowsInBothThemes(kFaces[i].json, kFaces[i].name);
  for (uint8_t i = 0; i < faceCount(); i++) readableAbove(kFaces[i].json, (uint32_t)strlen(kFaces[i].json), kFaces[i].name);
  DIR* d = opendir("docs/screens");
  TEST_ASSERT_NOT_NULL(d);
  uint8_t files = 0;
  while (dirent* e = readdir(d)) {
    if (!strstr(e->d_name, ".json")) continue;
    char path[96], b[kScreenMax];
    snprintf(path, sizeof path, "docs/screens/%s", e->d_name);
    readableAbove(b, readDoc(path, b, sizeof b), path);
    files++;
  }
  closedir(d);
  TEST_ASSERT_TRUE(files >= 4);
  for (uint8_t l = 0; l < kLayoutsN; l++)
    for (uint8_t q = 0; q < kLayouts[l].n; q++) TEST_ASSERT_TRUE_MESSAGE(kLayouts[l].slot[q].r.y + kLayouts[l].slot[q].r.h <= kSafeH, kLayouts[l].name);
}
void layout_rejects() {
  const char* bad[] = {
    "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"rect\",\"slot\":\"main\",\"c\":\"#FFFFFF\"}]}",                          // no layout
    "{\"v\":1,\"bg\":\"#000000\",\"layout\":\"halves\",\"items\":[{\"t\":\"rect\",\"slot\":\"main\",\"c\":\"#FFFFFF\"}]}",      // not its slot
    "{\"v\":1,\"bg\":\"#000000\",\"layout\":\"grid\",\"items\":[]}",                                                              // no such layout
    "{\"v\":1,\"bg\":\"#000000\",\"layout\":\"full\",\"layout\":\"full\",\"items\":[]}",                                         // twice
    "{\"v\":1,\"bg\":\"#000000\",\"layout\":\"full\",\"items\":[{\"t\":\"rect\",\"slot\":\"main\",\"x\":0,\"c\":\"#FFFFFF\"}]}", // slot and x
    "{\"v\":1,\"bg\":\"#000000\",\"layout\":\"full\",\"items\":[{\"t\":\"rect\",\"slot\":\"main\",\"slot\":\"main\",\"c\":\"#FFFFFF\"}]}",
    "{\"v\":1,\"bg\":\"#000000\",\"layout\":\"full\",\"items\":[{\"t\":\"companion\",\"slot\":\"main\"}]}",                     // walks, no place
    "{\"v\":1,\"bg\":\"#000000\",\"layout\":\"full\",\"items\":[{\"t\":\"rect\",\"slot\":\"main\"}]}",                         // no c anywhere
    "{\"v\":1,\"bg\":\"#000000\",\"layout\":1,\"items\":[]}",
    "{\"v\":1,\"bg\":\"#000000\",\"h12\":1,\"items\":[]}",
    "{\"v\":1,\"bg\":\"#000000\",\"c\":\"red\",\"items\":[]}",
  };
  const ScrErr want[] = {ScrErr::Field, ScrErr::Field, ScrErr::Field, ScrErr::Field, ScrErr::Field, ScrErr::Field, ScrErr::Field,
                         ScrErr::Field, ScrErr::Field, ScrErr::Field, ScrErr::Color};
  for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) TEST_ASSERT_EQUAL_MESSAGE(want[i], parse(bad[i]), bad[i]);
  // A box bigger than its slot is refused, even where the screen would hold it (a 54 px clock in a 32 px band).
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parse("{\"v\":1,\"bg\":\"#000000\",\"layout\":\"bands\",\"items\":[{\"t\":\"clock\",\"slot\":\"top\",\"c\":\"#FFFFFF\"}]}"));
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parse("{\"v\":1,\"bg\":\"#000000\",\"layout\":\"bands\",\"items\":[{\"t\":\"rect\",\"slot\":\"bottom\",\"w\":240,\"h\":40,\"c\":\"#FFFFFF\"}]}"));
}
// h12: item -> face -> system (kH12Inherit, drawn as Frame.h12). c: item -> face (rect and clock need one).
void face_defaults_inherit() {
  Screen s;
  const char* f = "{\"v\":1,\"bg\":\"#000000\",\"h12\":true,\"c\":\"#FF0000\",\"items\":[{\"t\":\"clock\",\"x\":0,\"y\":0},"
                  "{\"t\":\"clock\",\"x\":0,\"y\":100,\"h12\":false,\"c\":\"#0000FF\"},{\"t\":\"rect\",\"x\":0,\"y\":200,\"w\":9,\"h\":9}]}";
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(f, (uint32_t)strlen(f), &s));
  TEST_ASSERT_EQUAL_UINT8(kH12On, s.items[0].h12);  TEST_ASSERT_EQUAL_HEX16(0xF800, s.items[0].c);   // from the face
  TEST_ASSERT_EQUAL_UINT8(kH12Off, s.items[1].h12); TEST_ASSERT_EQUAL_HEX16(0x001F, s.items[1].c);   // its own
  TEST_ASSERT_EQUAL_HEX16(0xF800, s.items[2].c);
  f = "{\"v\":1,\"bg\":\"#000000\",\"h12\":false,\"items\":[{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\"}]}";
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(f, (uint32_t)strlen(f), &s));
  TEST_ASSERT_EQUAL_UINT8(kH12Off, s.items[0].h12);   // the face says 24-hour: the system no longer decides
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"clock\",\"x\":0,\"y\":0}"));   // no c, no face c
}
// A "t" this build has no component for is left out, not an error (ADR-0005 decision 5); the first names are kept.
void parse_drops_unknown_t() {
  Screen s;
  ScrDrop d;
  const char* js = "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"qr\",\"x\":0,\"y\":0,\"zz\":[1]},{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\"},{\"t\":\"qr\"}]}";
  TEST_ASSERT_EQUAL(ScrErr::Field, screenParse(js, (uint32_t)strlen(js), &s));   // a dropped item is still single values
  js = "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"qr\",\"zz\":1},{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\"},{\"t\":\"qr\"}]}";
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(js, (uint32_t)strlen(js), &s, &d));
  TEST_ASSERT_EQUAL_UINT8(1, s.n);
  TEST_ASSERT_TRUE(s.items[0].t == componentFind("clock"));
  TEST_ASSERT_EQUAL_UINT8(2, s.dropped);
  TEST_ASSERT_EQUAL_UINT8(2, d.n);
  TEST_ASSERT_EQUAL_UINT8(2, d.len[0]);
  TEST_ASSERT_EQUAL_MEMORY("qr", js + d.at[1], 2);
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":5}"));   // t must still be a string
}
void parse_rejects_string_num() {
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"rect\",\"x\":\"4\",\"y\":0,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"rect\",\"x\":1.5,\"y\":0,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\",\"h12\":1}"));
}
void parse_rejects_fields() {
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\",\"z\":1}"));  // unknown key
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":1,\"c\":\"#FFFFFF\"}"));                   // missing h
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"clock\",\"x\":0,\"y\":0,\"w\":9,\"c\":\"#FFFFFF\"}"));                  // clock has no w
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"rect\",\"x\":0,\"x\":0,\"y\":0,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\"}"));    // duplicate
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"t\":\"rect\",\"x\":[0],\"y\":0,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\"}"));          // nested
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("{\"x\":0}"));                                                                    // no t
  TEST_ASSERT_EQUAL(ScrErr::Field, parseItem1("5"));
  TEST_ASSERT_EQUAL(ScrErr::Field, parse("{\"v\":1,\"items\":[]}"));                                                            // no bg
  TEST_ASSERT_EQUAL(ScrErr::Field, parse("{\"v\":1,\"bg\":\"#000000\",\"items\":[],\"q\":1}"));
}
void parse_rejects_color() {
  TEST_ASSERT_EQUAL(ScrErr::Color, parseItem1("{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":1,\"h\":1,\"c\":\"#FFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Color, parseItem1("{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":1,\"h\":1,\"c\":\"white\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Color, parseItem1("{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":1,\"h\":1,\"c\":\"#GGGGGG\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Color, parse("{\"v\":1,\"bg\":\"black\",\"items\":[]}"));
}
void parse_rejects_bounds() {
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"clock\",\"x\":25,\"y\":0,\"c\":\"#FFFFFF\"}"));     // 25 + 216 > 240
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"clock\",\"x\":0,\"y\":187,\"c\":\"#FFFFFF\"}"));   // 187 + 54 > 240
  TEST_ASSERT_EQUAL(ScrErr::Ok,     parseItem1("{\"t\":\"clock\",\"x\":24,\"y\":186,\"c\":\"#FFFFFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":0,\"h\":1,\"c\":\"#FFFFFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"rect\",\"x\":0,\"y\":-1,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":241,\"h\":1,\"c\":\"#FFFFFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"rect\",\"x\":239,\"y\":0,\"w\":2,\"h\":1,\"c\":\"#FFFFFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":99999999999,\"h\":1,\"c\":\"#FFFFFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Ok,     parseItem1("{\"t\":\"rect\",\"x\":239,\"y\":239,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\"}"));
}
void parse_failure_keeps_out() {
  Screen a, b;
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(kScreenDefault, (uint32_t)strlen(kScreenDefault), &a));
  b = a;
  const char* bad = "{\"v\":1,\"bg\":\"#FF0000\",\"items\":[{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\"},{\"t\":\"rect\"}]}";
  TEST_ASSERT_EQUAL(ScrErr::Field, screenParse(bad, (uint32_t)strlen(bad), &a));
  TEST_ASSERT_EQUAL_MEMORY(&b, &a, sizeof a);
}
void parse_rejects_key_without_value() {
  Screen a; memset(&a, 0, sizeof a);
  const char* ok = "{\"v\":1,\"bg\":\"#000000\",\"items\":[]}";
  TEST_ASSERT_EQUAL(ScrErr::Ok, screenParse(ok, (uint32_t)strlen(ok), &a));
  Screen b = a;
  const char* bad = "{\"v\":1,\"bg\":\"#FF0000\",\"items\"}";   // stale tokens from the parse above
  TEST_ASSERT_EQUAL(ScrErr::Syntax, screenParse(bad, (uint32_t)strlen(bad), &a));
  TEST_ASSERT_EQUAL_MEMORY(&b, &a, sizeof a);
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parseItem1("{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\"}"));
  char s[1200]; int n = snprintf(s, sizeof s, "{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\",\"h12\":true},{");
  for (int i = 0; i < 98; i++) n += snprintf(s + n, sizeof s - n, "\"a\":1,");
  snprintf(s + n, sizeof s - n, "\"c\"}");
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parseItem1(s));                       // last key's value would sit past the end
}
void parse_rejects_int16_wrap() {
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"rect\",\"x\":65536,\"y\":0,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"rect\",\"x\":-65536,\"y\":0,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"rect\",\"x\":0,\"y\":0,\"w\":65776,\"h\":1,\"c\":\"#FFFFFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Bounds, parseItem1("{\"t\":\"clock\",\"x\":65536,\"y\":0,\"c\":\"#FFFFFF\"}"));
}
void parse_rejects_separators() {
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parse("{\"v\":1,\"bg\":\"#000000\",\"items\":[],}"));
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parse("{\"v\":1,\"bg\":\"#000000\",\"items\":[,]}"));
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parse("{\"v\":1 \"bg\":\"#000000\" \"items\":[]}"));
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parse("{\"v\":1:2,\"bg\":\"#000000\",\"items\":[]}"));
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parseItem1("{\"t\":\"clock\",\"x\":0,\"y\":0,\"c\":\"#FFFFFF\" \"h12\":true}"));
  TEST_ASSERT_EQUAL(ScrErr::Ok, parse(" {\n\t\"v\" : 1 ,\r\n\"bg\":\"#000000\", \"items\" : [ ] } "));
}
void parse_rejects_leading_zero() {
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parseItem1("{\"t\":\"rect\",\"x\":007,\"y\":0,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\"}"));
  TEST_ASSERT_EQUAL(ScrErr::Syntax, parse("{\"v\":01,\"bg\":\"#000000\",\"items\":[]}"));
  TEST_ASSERT_EQUAL(ScrErr::Ok, parseItem1("{\"t\":\"rect\",\"x\":0,\"y\":10,\"w\":1,\"h\":1,\"c\":\"#FFFFFF\"}"));
}
void parse_token_cap_outside_items_is_field() {
  char b[1200]; int n = snprintf(b, sizeof b, "{\"v\":1,\"bg\":\"#000000\",\"items\":[],\"zz\":[");
  for (int i = 0; i < 300; i++) n += snprintf(b + n, sizeof b - n, "%s1", i ? "," : "");
  snprintf(b + n, sizeof b - n, "]}");
  TEST_ASSERT_EQUAL(ScrErr::Field, parse(b));
}
void err_names() {
  TEST_ASSERT_EQUAL_STRING("too_big", scrErrName(ScrErr::TooBig));
  TEST_ASSERT_EQUAL_STRING("bounds", scrErrName(ScrErr::Bounds));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(parse_chuva_default_ok); RUN_TEST(default_matches_doc); RUN_TEST(parse_clock_doc_ok); RUN_TEST(clock_face_matches_doc); RUN_TEST(jelly_face_matches_doc);
  RUN_TEST(parse_rejects_clock_size_bad); RUN_TEST(parse_rejects_bars_offscreen); RUN_TEST(parse_rejects_chuva_fields_and_twice); RUN_TEST(parse_key_order_free);
  RUN_TEST(parse_accepts_16_items); RUN_TEST(parse_rejects_too_big); RUN_TEST(parse_rejects_syntax);
  RUN_TEST(parse_rejects_version); RUN_TEST(parse_rejects_17_items); RUN_TEST(parse_drops_unknown_t); RUN_TEST(parse_clock_h12_three_states);
  RUN_TEST(layout_slots_parse_as_xy); RUN_TEST(layout_every_slot_takes_a_rect); RUN_TEST(layout_rejects); RUN_TEST(readable_items_stay_in_the_whole_rows); RUN_TEST(face_defaults_inherit);
  RUN_TEST(parse_rejects_string_num); RUN_TEST(parse_rejects_fields); RUN_TEST(parse_rejects_color);
  RUN_TEST(parse_companion); RUN_TEST(parse_jelly); RUN_TEST(parse_forecast); RUN_TEST(parse_rejects_bounds); RUN_TEST(parse_failure_keeps_out); RUN_TEST(err_names);
  RUN_TEST(parse_rejects_key_without_value); RUN_TEST(parse_rejects_int16_wrap); RUN_TEST(parse_rejects_separators);
  RUN_TEST(parse_rejects_leading_zero); RUN_TEST(parse_token_cap_outside_items_is_field);
  return UNITY_END();
}
