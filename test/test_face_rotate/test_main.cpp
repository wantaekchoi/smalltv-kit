#include <unity.h>
#include <stdio.h>
#include <string.h>
#include "face_rotate.h"

void setUp() {}
void tearDown() {}

static constexpr uint32_t kMin = 60000;

void off_stays_off() {
  FaceRotate r;
  TEST_ASSERT_FALSE(r.step(0, 0, false));
  TEST_ASSERT_FALSE(r.step(100 * kMin, 0, false));
  TEST_ASSERT_EQUAL_INT8(-1, r.face);
}
void turns_in_order_and_wraps() {
  FaceRotate r;
  TEST_ASSERT_TRUE(r.step(1000, 5, false)); TEST_ASSERT_EQUAL_INT8(0, r.face);   // on: 날씨 at once
  TEST_ASSERT_FALSE(r.step(1000 + 5 * kMin - 1, 5, false));
  for (uint8_t i = 1; i <= faceCount(); i++) {   // every built-in face in turn, then 날씨 again
    TEST_ASSERT_TRUE(r.step(1000 + i * 5 * kMin, 5, false));
    TEST_ASSERT_EQUAL_INT8(i % faceCount(), r.face);
  }
}
void off_goes_back_to_saved() {
  FaceRotate r;
  r.step(0, 1, false); r.step(kMin, 1, false);
  TEST_ASSERT_TRUE(r.step(kMin + 1, 0, false)); TEST_ASSERT_EQUAL_INT8(-1, r.face);
  TEST_ASSERT_FALSE(r.step(kMin + 2, 0, false));
}
// Flight screen or night: no change while held, then a whole interval from when the hold lifted.
void hold_defers() {
  FaceRotate r;
  r.step(0, 1, false);
  TEST_ASSERT_FALSE(r.step(30000, 1, true));
  TEST_ASSERT_FALSE(r.step(10 * kMin, 1, true));
  TEST_ASSERT_EQUAL_INT8(0, r.face);
  TEST_ASSERT_FALSE(r.step(10 * kMin + kMin - 1, 1, false));
  TEST_ASSERT_TRUE(r.step(11 * kMin, 1, false)); TEST_ASSERT_EQUAL_INT8(1, r.face);
}
void survives_millis_wrap() {
  FaceRotate r;
  uint32_t t0 = 0xFFFFFFFFu - 20000;   // 20 s before millis() wraps
  r.step(t0, 1, false);
  TEST_ASSERT_FALSE(r.step(t0 + 30000, 1, false));   // wrapped, 30 s in
  TEST_ASSERT_TRUE(r.step(t0 + kMin, 1, false)); TEST_ASSERT_EQUAL_INT8(1, r.face);
}
void interval_change_applies_to_current_face() {
  FaceRotate r;
  r.step(0, 30, false);
  TEST_ASSERT_FALSE(r.step(2 * kMin, 30, false));
  TEST_ASSERT_TRUE(r.step(2 * kMin, 1, false)); TEST_ASSERT_EQUAL_INT8(1, r.face);
}

void every_30_seconds() {
  FaceRotate r;
  TEST_ASSERT_TRUE(r.step(1000, kRotate30s, false)); TEST_ASSERT_EQUAL_INT8(0, r.face);
  TEST_ASSERT_FALSE(r.step(1000 + 29999, kRotate30s, false));
  TEST_ASSERT_TRUE(r.step(1000 + 30000, kRotate30s, false)); TEST_ASSERT_EQUAL_INT8(1, r.face);
  TEST_ASSERT_TRUE(r.step(1000 + 60000, kRotate30s, false)); TEST_ASSERT_EQUAL_INT8(2 % faceCount(), r.face);
  TEST_ASSERT_EQUAL_UINT32(30000, rotateMs(kRotate30s)); TEST_ASSERT_EQUAL_UINT32(5 * kMin, rotateMs(5));
}

// Settings::rotateFaces: only the picked faces, in kFaces order; one face stays; bits past faceCount() are ignored and
// nothing left means every face.
void picked_faces_only() {
  TEST_ASSERT_TRUE(faceCount() >= 3);
  FaceRotate r;
  const uint32_t pick = 1u << 1 | 1u << (faceCount() - 1);   // the clock and the last face
  TEST_ASSERT_TRUE(r.step(0, 1, false, pick)); TEST_ASSERT_EQUAL_INT8(1, r.face);   // first picked, at once
  TEST_ASSERT_TRUE(r.step(kMin, 1, false, pick)); TEST_ASSERT_EQUAL_INT8(faceCount() - 1, r.face);
  TEST_ASSERT_TRUE(r.step(2 * kMin, 1, false, pick)); TEST_ASSERT_EQUAL_INT8(1, r.face);   // wraps over the rest
}
void one_face_stays() {
  FaceRotate r;
  TEST_ASSERT_TRUE(r.step(0, 1, false, 1u << 2)); TEST_ASSERT_EQUAL_INT8(2, r.face);
  TEST_ASSERT_FALSE(r.step(kMin, 1, false, 1u << 2)); TEST_ASSERT_FALSE(r.step(5 * kMin, 1, false, 1u << 2));
  TEST_ASSERT_EQUAL_INT8(2, r.face);
}
void unpicked_current_moves_on() {   // the face on the glass was taken out: the next picked one after it, at once
  FaceRotate r;
  r.step(0, 30, false); r.step(30 * kMin, 30, false);   // face 1, just up
  TEST_ASSERT_FALSE(r.step(30 * kMin + 1, 30, true, 1u << 0));   // held: stays
  TEST_ASSERT_TRUE(r.step(30 * kMin + 2, 30, false, 1u << 0)); TEST_ASSERT_EQUAL_INT8(0, r.face);
  TEST_ASSERT_FALSE(r.step(30 * kMin + 3, 30, false, 1u << 0));   // then a whole interval again
  TEST_ASSERT_FALSE(r.step(59 * kMin, 30, false, 1u << 0 | 1u << 1));
  TEST_ASSERT_TRUE(r.step(61 * kMin, 30, false, 1u << 0 | 1u << 1)); TEST_ASSERT_EQUAL_INT8(1, r.face);
}
// A mask saved under another face list (another order) reads as every face; under this one it is kept.
void other_face_list_reads_all() {
  char n[3][16];
  for (int i = 0; i < 3; i++) memcpy(n[i], kFaces[i].name, 16);
  uint32_t h = kRotateHash0, w = rotateHashName(rotateHashName(kRotateHash0, n[1]), n[0]);   // the first two swapped
  for (uint8_t i = 0; i < faceCount(); i++) h = rotateHashName(h, kFaces[i].name);
  for (uint8_t i = 2; i < faceCount(); i++) w = rotateHashName(w, kFaces[i].name);
  TEST_ASSERT_EQUAL_HEX8(rotateHashFold(h), rotateHash());
  uint8_t swapped = rotateHashFold(w);
  TEST_ASSERT_NOT_EQUAL(rotateHash(), swapped);
  Settings s; settingsDefaults(&s);
  s.rotateFaces = 0x5; s.facesHash = swapped;
  TEST_ASSERT_EQUAL_HEX32(0, rotateFacesOf(s));
  FaceRotate r;
  r.step(0, 1, false, rotateFacesOf(s)); r.step(kMin, 1, false, rotateFacesOf(s));
  TEST_ASSERT_EQUAL_INT8(1, r.face);   // face 1 is not in 0x5: the mask was dropped
  s.facesHash = rotateHash();
  TEST_ASSERT_EQUAL_HEX32(0x5, rotateFacesOf(s));
  settingsDefaults(&s);
  TEST_ASSERT_EQUAL_HEX32(0, rotateFacesOf(s));   // defaults and v3 records: every face, whatever the hash
}
void beyond_count_ignored() {
  TEST_ASSERT_TRUE(faceCount() < 32);
  const uint32_t all = (1u << faceCount()) - 1;
  TEST_ASSERT_EQUAL_HEX32(all, rotateSet(0));
  TEST_ASSERT_EQUAL_HEX32(all, rotateSet(1u << 31));        // only faces this build lacks: every face
  TEST_ASSERT_EQUAL_HEX32(0x4, rotateSet(0x4 | 1u << 31));
  FaceRotate r;
  r.step(0, 1, false, 1u << 31);
  TEST_ASSERT_EQUAL_INT8(0, r.face);
  TEST_ASSERT_TRUE(r.step(kMin, 1, false, 1u << 31)); TEST_ASSERT_EQUAL_INT8(1, r.face);
}
void names_round_trip() {
  char a[16], b[16], list[40], out[32 * 16];
  memcpy(a, kFaces[0].name, 16); memcpy(b, kFaces[2].name, 16);
  snprintf(list, sizeof list, "%s,%s", b, a);   // any order in, kFaces order out
  uint32_t m = 99;
  TEST_ASSERT_TRUE(rotateParse(list, &m)); TEST_ASSERT_EQUAL_HEX32(0x5, m);
  rotateNames(m, out, sizeof out);
  snprintf(list, sizeof list, "%s,%s", a, b);
  TEST_ASSERT_EQUAL_STRING(list, out);
  TEST_ASSERT_TRUE(rotateParse("", &m)); TEST_ASSERT_EQUAL_HEX32(0, m);   // empty: every face
  rotateNames(0, out, sizeof out); TEST_ASSERT_EQUAL_STRING("", out);
  rotateNames(1u << 31, out, sizeof out); TEST_ASSERT_EQUAL_STRING("", out);
  m = 7;
  const char* bad[] = {"nope", ",", "clock,", ",clock", "clock,,clock", "cloc", "clockx", "CLOCK", "clock\x20"};
  for (const char* x : bad) { TEST_ASSERT_FALSE_MESSAGE(rotateParse(x, &m), x); }
  TEST_ASSERT_EQUAL_HEX32(7, m);   // untouched on a refusal
  TEST_ASSERT_TRUE(rotateParse("clock", &m)); TEST_ASSERT_EQUAL_HEX32(0x2, m);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(off_stays_off); RUN_TEST(turns_in_order_and_wraps); RUN_TEST(off_goes_back_to_saved);
  RUN_TEST(hold_defers); RUN_TEST(survives_millis_wrap); RUN_TEST(interval_change_applies_to_current_face);
  RUN_TEST(every_30_seconds); RUN_TEST(picked_faces_only); RUN_TEST(one_face_stays);
  RUN_TEST(unpicked_current_moves_on); RUN_TEST(beyond_count_ignored); RUN_TEST(other_face_list_reads_all); RUN_TEST(names_round_trip);
  return UNITY_END();
}
