#include <stddef.h>
#include <string.h>
#include <unity.h>
#include "fake_flash.h"
#include "settings.h"
#include "render.h"   // kThemeAuto, kThemeLight
#include "crc32.h"

void setUp() {}
void tearDown() {}

static Settings mk(const char* city) {
  Settings s; settingsDefaults(&s);
  strncpy(s.city, city, sizeof(s.city) - 1);
  return s;
}

void crc_known_vector()            { TEST_ASSERT_EQUAL_HEX32(0xCBF43926, crc32((const uint8_t*)"123456789", 9)); }
void empty_flash_loads_defaults()  { FakeFlash a,b; SettingsStore st(a,b); Settings s; TEST_ASSERT_FALSE(st.load(&s)); TEST_ASSERT_EQUAL_STRING("KST-9", s.tz); TEST_ASSERT_EQUAL(-1, st.slot()); }
void save_then_load_roundtrip() {
  FakeFlash a,b; SettingsStore st(a,b);
  TEST_ASSERT_TRUE(st.save(mk("Test")));
  SettingsStore st2(a,b); Settings s;
  TEST_ASSERT_TRUE(st2.load(&s));
  TEST_ASSERT_EQUAL_STRING("Test", s.city);
  TEST_ASSERT_EQUAL_UINT32(1, st2.seq());
}
void alternates_sectors() {
  FakeFlash a,b; SettingsStore st(a,b);
  st.save(mk("1")); TEST_ASSERT_EQUAL(0, st.slot()); TEST_ASSERT_EQUAL_UINT32(1, st.seq());
  st.save(mk("2")); TEST_ASSERT_EQUAL(1, st.slot()); TEST_ASSERT_EQUAL_UINT32(2, st.seq());
  st.save(mk("3")); TEST_ASSERT_EQUAL(0, st.slot()); TEST_ASSERT_EQUAL_UINT32(3, st.seq());
}
void same_value_no_write() {
  FakeFlash a,b; SettingsStore st(a,b);
  Settings x = mk("X");
  TEST_ASSERT_TRUE(st.save(x));
  TEST_ASSERT_FALSE(st.save(x));
  TEST_ASSERT_EQUAL_UINT32(1, st.seq());
  SettingsStore st2(a,b); Settings s; st2.load(&s);
  TEST_ASSERT_FALSE(st2.save(x));
  TEST_ASSERT_EQUAL_UINT32(1, st2.seq());
}
void torn_write_keeps_previous() {
  FakeFlash a,b; SettingsStore st(a,b);
  st.save(mk("x")); b.tearNextWrite(0x0000FFFF); st.save(mk("y"));
  SettingsStore st2(a,b); Settings s;
  TEST_ASSERT_TRUE(st2.load(&s)); TEST_ASSERT_EQUAL_STRING("x", s.city);
}
void interrupted_erase_keeps_other() {
  FakeFlash a,b; SettingsStore st(a,b);
  st.save(mk("x")); b.failNextEraseAfter(10);
  TEST_ASSERT_FALSE(st.save(mk("y")));
  SettingsStore st2(a,b); Settings s;
  TEST_ASSERT_TRUE(st2.load(&s)); TEST_ASSERT_EQUAL_STRING("x", s.city);
}
void bad_crc_ignored() {
  FakeFlash a,b; SettingsStore st(a,b); uint32_t z = 0; Settings s;
  st.save(mk("x")); st.save(mk("y"));            // x in a, y in b
  b.write(3, &z, 1);                              // corrupt a payload word of y
  SettingsStore st2(a,b);
  TEST_ASSERT_TRUE(st2.load(&s)); TEST_ASSERT_EQUAL_STRING("x", s.city); TEST_ASSERT_EQUAL(0, st2.slot());
  a.write(3, &z, 1);                              // both broken
  SettingsStore st3(a,b);
  TEST_ASSERT_FALSE(st3.load(&s)); TEST_ASSERT_EQUAL_STRING("KST-9", s.tz); TEST_ASSERT_EQUAL(-1, st3.slot());
}
void unknown_version_not_erased() {
  FakeFlash a,b; SettingsStore st(a,b); Settings s;
  st.save(mk("x"));                               // v4 record in a, then copy it as a v5 with a good crc
  FakeFlash c;
  uint32_t w[29]; a.read(0, w, 29);
  w[1] = (w[1] & 0xFFFF0000u) | 5u;
  w[28] = crc32((const uint8_t*)w, 112);
  TEST_ASSERT_TRUE(c.write(0, w, 29));
  SettingsStore st2(c,b);
  TEST_ASSERT_FALSE(st2.load(&s));
  TEST_ASSERT_EQUAL_STRING("KST-9", s.tz);
  uint32_t r[29]; c.read(0, r, 29);
  TEST_ASSERT_EQUAL_HEX32_ARRAY(w, r, 29);
}
void validate_rejects() {
  Settings s = mk("ok");
  TEST_ASSERT_EQUAL(SetErr::Ok, settingsValidate(s));
  Settings t = s; t.tz[0] = 0;                     TEST_ASSERT_EQUAL(SetErr::Tz, settingsValidate(t));
  t = s; memset(t.tz, 'A', 48);                    TEST_ASSERT_EQUAL(SetErr::Tz, settingsValidate(t));
  t = s; t.tz[0] = ' ';                            TEST_ASSERT_EQUAL(SetErr::Tz, settingsValidate(t));
  t = s; t.latE6 = 90000001;                       TEST_ASSERT_EQUAL(SetErr::Lat, settingsValidate(t));
  t = s; t.lonE6 = -180000001;                     TEST_ASSERT_EQUAL(SetErr::Lon, settingsValidate(t));
  t = s; strcpy(t.city, "a\"b");                   TEST_ASSERT_EQUAL(SetErr::City, settingsValidate(t));
  t = s; strcpy(t.city, "a\\b");                   TEST_ASSERT_EQUAL(SetErr::City, settingsValidate(t));
  t = s; strcpy(t.city, "a\nb");                   TEST_ASSERT_EQUAL(SetErr::City, settingsValidate(t));
  t = s; memset(t.city, 'a', 32);                  TEST_ASSERT_EQUAL(SetErr::City, settingsValidate(t));
  t = s; t.latE6 = -90000000; t.lonE6 = 180000000; TEST_ASSERT_EQUAL(SetErr::Ok, settingsValidate(t));
  t = s; t.theme = 3;                              TEST_ASSERT_EQUAL(SetErr::Theme, settingsValidate(t));
  t = s; t.theme = 255;                            TEST_ASSERT_EQUAL(SetErr::Theme, settingsValidate(t));
  for (uint8_t v = 0; v <= 2; v++) { t = s; t.theme = v; TEST_ASSERT_EQUAL(SetErr::Ok, settingsValidate(t)); }
}

// A T4 record: version 1, 88-byte payload (tz[48] latE6 lonE6 city[32]), 26 words.
static void putV1(FakeFlash& f, uint32_t seq, const char* tz, int32_t lat, int32_t lon, const char* city) {
  uint32_t w[26] = {};
  w[0] = SettingsStore::kMagic; w[1] = 1u | (88u << 16); w[2] = seq;
  char* p = (char*)&w[3];
  strncpy(p, tz, 47); memcpy(p + 48, &lat, 4); memcpy(p + 52, &lon, 4); strncpy(p + 56, city, 31);
  w[25] = crc32((const uint8_t*)w, 100);
  TEST_ASSERT_TRUE(f.write(0, w, 26));
}
void v1_migrates() {
  FakeFlash a,b; putV1(a, 5, "JST-9", 35000000, 139000000, "Tokyo");
  int a0 = a.ops(), b0 = b.ops();
  SettingsStore st(a,b); Settings s;
  TEST_ASSERT_TRUE(st.load(&s));
  TEST_ASSERT_EQUAL_STRING("JST-9", s.tz); TEST_ASSERT_EQUAL_INT32(35000000, s.latE6);
  TEST_ASSERT_EQUAL_INT32(139000000, s.lonE6); TEST_ASSERT_EQUAL_STRING("Tokyo", s.city);
  TEST_ASSERT_EQUAL_UINT8(160, s.bri); TEST_ASSERT_EQUAL_UINT8(40, s.nightBri);
  TEST_ASSERT_EQUAL_UINT8(23, s.nightFrom); TEST_ASSERT_EQUAL_UINT8(7, s.nightTo);
  TEST_ASSERT_EQUAL_UINT32(5, st.seq());
  TEST_ASSERT_EQUAL(a0, a.ops()); TEST_ASSERT_EQUAL(b0, b.ops());       // load wrote nothing
  TEST_ASSERT_FALSE(st.save(s));                                        // unchanged: still nothing
  TEST_ASSERT_EQUAL(a0, a.ops()); TEST_ASSERT_EQUAL(b0, b.ops());
  s.bri = 99;
  TEST_ASSERT_TRUE(st.save(s));                                         // v2 goes to the other sector
  TEST_ASSERT_EQUAL(1, st.slot()); TEST_ASSERT_EQUAL_UINT32(6, st.seq());
  SettingsStore st2(a,b); Settings r;
  TEST_ASSERT_TRUE(st2.load(&r)); TEST_ASSERT_EQUAL_UINT8(99, r.bri); TEST_ASSERT_EQUAL_STRING("Tokyo", r.city);
}
void v2_roundtrip() {
  FakeFlash a,b; SettingsStore st(a,b);
  Settings x = mk("C"); x.bri = 255; x.nightBri = 0; x.nightFrom = 22; x.nightTo = 6;
  TEST_ASSERT_TRUE(st.save(x));
  SettingsStore st2(a,b); Settings s;
  TEST_ASSERT_TRUE(st2.load(&s));
  TEST_ASSERT_EQUAL_UINT8(255, s.bri); TEST_ASSERT_EQUAL_UINT8(0, s.nightBri);
  TEST_ASSERT_EQUAL_UINT8(22, s.nightFrom); TEST_ASSERT_EQUAL_UINT8(6, s.nightTo);
}
void v2_preferred_over_v1() {
  FakeFlash a,b; putV1(a, 5, "JST-9", 0, 0, "old");
  SettingsStore st(a,b); Settings x = mk("new"); st.load(&x); strcpy(x.city, "new");
  TEST_ASSERT_TRUE(st.save(x));                                         // v2, seq 6, in b
  SettingsStore st2(a,b); Settings s;
  TEST_ASSERT_TRUE(st2.load(&s));
  TEST_ASSERT_EQUAL_STRING("new", s.city); TEST_ASSERT_EQUAL_UINT32(6, st2.seq()); TEST_ASSERT_EQUAL(1, st2.slot());
}
// A v2 record (92-byte payload: v1 + bri nightBri nightFrom nightTo, 27 words), as the firmware before rotation wrote it.
static void putV2(FakeFlash& f, uint32_t seq, const char* city, uint8_t bri) {
  uint32_t w[27] = {};
  w[0] = SettingsStore::kMagic; w[1] = 2u | (92u << 16); w[2] = seq;
  char* p = (char*)&w[3];
  strncpy(p, "KST-9", 47); strncpy(p + 56, city, 31);
  p[88] = (char)bri; p[89] = 40; p[90] = 22; p[91] = 6;
  w[26] = crc32((const uint8_t*)w, 104);
  TEST_ASSERT_TRUE(f.write(0, w, 27));
}
void v2_migrates_rotation_off() {
  FakeFlash a,b; putV2(a, 9, "Seoul", 77);
  int a0 = a.ops(), b0 = b.ops();
  SettingsStore st(a,b); Settings s;
  TEST_ASSERT_TRUE(st.load(&s));
  TEST_ASSERT_EQUAL_STRING("Seoul", s.city); TEST_ASSERT_EQUAL_UINT8(77, s.bri);
  TEST_ASSERT_EQUAL_UINT8(22, s.nightFrom); TEST_ASSERT_EQUAL_UINT8(6, s.nightTo);
  TEST_ASSERT_EQUAL_UINT8(0, s.rotateMin);                              // the new field at its default: off
  TEST_ASSERT_EQUAL_UINT32(9, st.seq());
  TEST_ASSERT_FALSE(st.save(s));                                        // unchanged: no write
  TEST_ASSERT_EQUAL(a0, a.ops()); TEST_ASSERT_EQUAL(b0, b.ops());
  s.rotateMin = 5;
  TEST_ASSERT_TRUE(st.save(s));                                         // v3 into the other sector
  TEST_ASSERT_EQUAL(1, st.slot()); TEST_ASSERT_EQUAL_UINT32(10, st.seq());
  SettingsStore st2(a,b); Settings r;
  TEST_ASSERT_TRUE(st2.load(&r)); TEST_ASSERT_EQUAL_UINT8(5, r.rotateMin); TEST_ASSERT_EQUAL_UINT8(77, r.bri);
}
// 30 s is a rotateMin code, not a new field: the record keeps its version and size.
void rotate_30s_same_record() {
  FakeFlash a,b; SettingsStore st(a,b);
  Settings s = mk("ok");
  s.rotateMin = 5;
  TEST_ASSERT_TRUE(st.save(s));
  SettingsStore old(a,b); Settings r;
  TEST_ASSERT_TRUE(old.load(&r)); TEST_ASSERT_EQUAL_UINT8(5, r.rotateMin);
  r.rotateMin = 255;
  TEST_ASSERT_TRUE(old.save(r));
  SettingsStore st2(a,b); Settings q;
  TEST_ASSERT_TRUE(st2.load(&q)); TEST_ASSERT_EQUAL_UINT8(255, q.rotateMin);
  TEST_ASSERT_EQUAL_UINT32(4, SettingsStore::kVersion);
}
// theme took rsv[0]: a new record is auto; light survives a save and load in the same record.
void theme_same_record() {
  FakeFlash a,b; SettingsStore st(a,b);
  Settings s = mk("ok");
  TEST_ASSERT_EQUAL_UINT8(kThemeAuto, s.theme);
  TEST_ASSERT_TRUE(st.save(s));
  SettingsStore old(a,b); Settings r;
  TEST_ASSERT_TRUE(old.load(&r)); TEST_ASSERT_EQUAL_UINT8(kThemeAuto, r.theme);
  r.theme = kThemeLight;
  TEST_ASSERT_EQUAL(SetErr::Ok, settingsValidate(r));
  TEST_ASSERT_TRUE(old.save(r));
  SettingsStore st2(a,b); Settings q;
  TEST_ASSERT_TRUE(st2.load(&q)); TEST_ASSERT_EQUAL_UINT8(kThemeLight, q.theme);
  TEST_ASSERT_EQUAL_UINT32(4, SettingsStore::kVersion);
}
// A v3 record written before theme existed: bytes 92..95 rotateMin, h12, rsv[0], rsv[1], the last two always 0. It
// reads auto.
void old_record_reads_auto() {
  Settings s = mk("old");
  uint32_t w[28] = {};
  w[0] = SettingsStore::kMagic; w[1] = 3u | (96u << 16); w[2] = 7;
  memcpy(&w[3], &s, 92);
  uint8_t* p = (uint8_t*)&w[3];
  p[92] = 5; p[93] = 1; p[94] = 0; p[95] = 0;
  w[27] = crc32((const uint8_t*)w, 27 * 4);
  FakeFlash a,b; TEST_ASSERT_TRUE(a.write(0, w, 28));
  SettingsStore st(a,b); Settings r;
  TEST_ASSERT_TRUE(st.load(&r));
  TEST_ASSERT_EQUAL_UINT8(5, r.rotateMin); TEST_ASSERT_EQUAL_UINT8(1, r.h12);
  TEST_ASSERT_EQUAL_UINT8(kThemeAuto, r.theme);
  TEST_ASSERT_EQUAL(SetErr::Ok, settingsValidate(r));
}
// A v3 record (96-byte payload, 28 words, before rotateFaces): it reads every face in the rotation, a load writes
// nothing, and the first changed save puts a v4 (100 bytes) in the other sector that keeps the faces.
void v3_reads_every_face() {
  Settings s = mk("v3");
  uint32_t w[28] = {};
  w[0] = SettingsStore::kMagic; w[1] = 3u | (96u << 16); w[2] = 7;
  memcpy(&w[3], &s, 92);
  uint8_t* p = (uint8_t*)&w[3];
  p[92] = 5; p[93] = 0; p[94] = kThemeLight; p[95] = 0;
  w[27] = crc32((const uint8_t*)w, 27 * 4);
  FakeFlash a,b; TEST_ASSERT_TRUE(a.write(0, w, 28));
  int a0 = a.ops(), b0 = b.ops();
  SettingsStore st(a,b); Settings r;
  TEST_ASSERT_TRUE(st.load(&r));
  TEST_ASSERT_EQUAL_STRING("v3", r.city); TEST_ASSERT_EQUAL_UINT8(5, r.rotateMin); TEST_ASSERT_EQUAL_UINT8(kThemeLight, r.theme);
  TEST_ASSERT_EQUAL_HEX32(0, r.rotateFaces);                            // every face
  TEST_ASSERT_FALSE(st.save(r));
  TEST_ASSERT_EQUAL(a0, a.ops()); TEST_ASSERT_EQUAL(b0, b.ops());
  TEST_ASSERT_EQUAL_UINT8(0, r.facesHash);                              // was rsv[1], always 0
  TEST_ASSERT_EQUAL(95, (int)offsetof(Settings, facesHash));
  r.rotateFaces = 0x5; r.facesHash = 0xA7;
  TEST_ASSERT_TRUE(st.save(r));
  TEST_ASSERT_EQUAL(1, st.slot()); TEST_ASSERT_EQUAL_UINT32(8, st.seq());
  uint32_t v[2]; b.read(0, v, 2);
  TEST_ASSERT_EQUAL_HEX32(4u | (100u << 16), v[1]);
  SettingsStore st2(a,b); Settings q;
  TEST_ASSERT_TRUE(st2.load(&q));
  TEST_ASSERT_EQUAL_HEX32(0x5, q.rotateFaces); TEST_ASSERT_EQUAL_HEX8(0xA7, q.facesHash); TEST_ASSERT_EQUAL_UINT8(5, q.rotateMin); TEST_ASSERT_EQUAL_STRING("v3", q.city);
}
void rotate_values() {
  Settings s = mk("ok");
  TEST_ASSERT_EQUAL_UINT8(0, s.rotateMin); TEST_ASSERT_EQUAL_HEX32(0, s.rotateFaces);   // default: every face
  const uint8_t ok[] = {0, 1, 5, 10, 30, 255}, bad[] = {2, 3, 15, 60, 254};   // 255 = every 30 s
  for (uint8_t v : ok) { s.rotateMin = v; TEST_ASSERT_EQUAL(SetErr::Ok, settingsValidate(s)); }
  for (uint8_t v : bad) { s.rotateMin = v; TEST_ASSERT_EQUAL(SetErr::Rotate, settingsValidate(s)); }
}
void bri_range() {
  Settings s = mk("ok");
  s.bri = 0;   TEST_ASSERT_EQUAL(SetErr::Ok, settingsValidate(s));   // day 0 = off, same range as night
  s.bri = 1;   TEST_ASSERT_EQUAL(SetErr::Ok, settingsValidate(s));
  s.bri = 255; TEST_ASSERT_EQUAL(SetErr::Ok, settingsValidate(s));
  s.nightBri = 0; TEST_ASSERT_EQUAL(SetErr::Ok, settingsValidate(s));
}
void night_hours() {
  Settings s = mk("ok");
  s.nightFrom = 24; TEST_ASSERT_EQUAL(SetErr::Night, settingsValidate(s));
  s.nightFrom = 23; s.nightTo = 24; TEST_ASSERT_EQUAL(SetErr::Night, settingsValidate(s));
  s.nightFrom = 0; s.nightTo = 23; TEST_ASSERT_EQUAL(SetErr::Ok, settingsValidate(s));
}
void backlight_night_wraps() {
  Settings s = mk("ok");   // 23 -> 7, bri 160, nightBri 40
  TEST_ASSERT_EQUAL_UINT8(40, settingsBacklight(s, true, 23));
  TEST_ASSERT_EQUAL_UINT8(40, settingsBacklight(s, true, 3));
  TEST_ASSERT_EQUAL_UINT8(160, settingsBacklight(s, true, 7));
  TEST_ASSERT_EQUAL_UINT8(160, settingsBacklight(s, true, 12));
  s.nightFrom = 1; s.nightTo = 5;   // same-day span
  TEST_ASSERT_EQUAL_UINT8(40, settingsBacklight(s, true, 1));
  TEST_ASSERT_EQUAL_UINT8(160, settingsBacklight(s, true, 5));
  TEST_ASSERT_EQUAL_UINT8(160, settingsBacklight(s, true, 23));
}
void backlight_same_hours_no_night() {
  Settings s = mk("ok"); s.nightFrom = s.nightTo = 4;
  for (uint8_t h = 0; h < 24; h++) TEST_ASSERT_EQUAL_UINT8(160, settingsBacklight(s, true, h));
}
// The near-aircraft screen keeps out of the same hours the backlight dims.
void night_flag_matches_backlight() {
  Settings s = mk("ok");   // 23 -> 7
  for (uint8_t h = 0; h < 24; h++) TEST_ASSERT_EQUAL(settingsBacklight(s, true, h) == s.nightBri, settingsNight(s, true, h));
  TEST_ASSERT_FALSE(settingsNight(s, false, 3));
  s.nightFrom = s.nightTo = 4; TEST_ASSERT_FALSE(settingsNight(s, true, 4));
}
void backlight_no_time() {
  Settings s = mk("ok");
  TEST_ASSERT_EQUAL_UINT8(160, settingsBacklight(s, false, 3));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(crc_known_vector); RUN_TEST(empty_flash_loads_defaults); RUN_TEST(save_then_load_roundtrip);
  RUN_TEST(alternates_sectors); RUN_TEST(same_value_no_write); RUN_TEST(torn_write_keeps_previous);
  RUN_TEST(interrupted_erase_keeps_other); RUN_TEST(bad_crc_ignored); RUN_TEST(unknown_version_not_erased);
  RUN_TEST(validate_rejects); RUN_TEST(v1_migrates); RUN_TEST(v2_roundtrip); RUN_TEST(v2_preferred_over_v1);
  RUN_TEST(bri_range); RUN_TEST(night_hours); RUN_TEST(backlight_night_wraps);
  RUN_TEST(backlight_same_hours_no_night); RUN_TEST(backlight_no_time); RUN_TEST(night_flag_matches_backlight);
  RUN_TEST(v2_migrates_rotation_off); RUN_TEST(rotate_values); RUN_TEST(rotate_30s_same_record);
  RUN_TEST(theme_same_record); RUN_TEST(old_record_reads_auto); RUN_TEST(v3_reads_every_face);
  return UNITY_END();
}
