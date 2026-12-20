#include <unity.h>
#include <string.h>
#include "text.h"

void setUp() {}
void tearDown() {}

// Widths from the font (based on DOSGothic, 16 px): Hangul 16, digits and Latin 8, U+00B0 5, minus 6, times the scale
// (kText32: 2); space 5 in kText16, 6 in kText32.
void width_known_strings() {
  TEST_ASSERT_EQUAL_INT16(166, textWidth(kText32, "15시부터 비"));      // (8*2+16*3+16)*2+6
  TEST_ASSERT_EQUAL_INT16(236, textWidth(kText32, "12시간 비 없어요")); // (8*2+16*6)*2+6*2: the widest sentence fits 240
  TEST_ASSERT_EQUAL_INT16(220, textWidth(kText32, "9시간 비 없어요"));  // (8+16*6)*2+6*2
  TEST_ASSERT_EQUAL_INT16(106, textWidth(kText16, "시간 맞추는 중"));   // 16*6+5*2
  TEST_ASSERT_EQUAL_INT16(101, textWidth(kText16, "와이파이 끊김"));     // 16*6+5
  TEST_ASSERT_EQUAL_INT16(106, textWidth(kText16, "예보 12시간 전"));   // 16*5+8*2+5*2
  TEST_ASSERT_EQUAL_INT16(16, textWidth(kText16, "23"));
}

void missing_glyph_zero_width() {
  TEST_ASSERT_EQUAL_INT16(0, textWidth(kText32, "힣"));            // not in the subset
  TEST_ASSERT_EQUAL_INT16(0, textWidth(kText32, "늘"));            // the old sentences' glyphs are gone (오 is a station's)
  TEST_ASSERT_EQUAL_INT16(32, textWidth(kText32, "1힣5"));
  TEST_ASSERT_EQUAL_INT16(0, textWidth(kText16, "xyz"));          // only the mDNS name's lower case is in the subset
  TEST_ASSERT_EQUAL_INT16(0, textWidth(kText32, "\xFF\x80"));      // bad UTF-8
  TEST_ASSERT_EQUAL_INT16(16, textWidth(kText32, "1\xEC\x8B"));    // cut sequence at the end: stops at the 0
  TEST_ASSERT_EQUAL_INT16(0, textWidth(kText32, ""));
  TEST_ASSERT_EQUAL_INT16(0, textWidth(kText32, "\xC0\xA0"));        // overlong space
  TEST_ASSERT_EQUAL_INT16(0, textWidth(kText32, "\xE0\x80\xB1"));    // overlong '1'
  TEST_ASSERT_EQUAL_INT16(16, textWidth(kText32, "\xC2\xB1""1"));     // U+00B1 is not drawn, '1' is
  // Widest date line with two-digit temperatures (every Latin letter and digit is 8 px).
  TEST_ASSERT_EQUAL_INT16(168, textWidth(kText16, "12/31 MON -12\xC2\xB0 -10\xC2\xB0/-20\xC2\xB0"));
  TEST_ASSERT_EQUAL_INT16(5, textWidth(kText16, "\xC2\xB0"));       // U+00B0, drawn by gen_font.py
}

static uint16_t ref[240 * 29], tile[60 * 7 + 16];

// Drawing into a small area writes only that area, and the pixels equal the same area of a full draw.
// IP banner (normal.cpp): kText32 has '.', and the widest IPv4 text fits the 240 px screen.
void ip_fits_screen() {
  TEST_ASSERT_TRUE(textWidth(kText32, ".") > 0);
  TEST_ASSERT_TRUE(textWidth(kText32, "255.255.255.255") <= 240);
  // second line: the mDNS name "smalltv-<4 hex>.local" in kText16, every character drawn
  for (const char* c = "smaltv-0123456789abcdef."; *c; c++) {
    char one[2] = {*c, 0};
    TEST_ASSERT_TRUE_MESSAGE(textWidth(kText16, one) > 0, one);
  }
  TEST_ASSERT_TRUE(textWidth(kText16, "smalltv-dddd.local") <= 240);
}

void clip_inside_area() {
  const char* s = "15시부터 비";
  for (auto& p : ref) p = 0x0841;
  drawText(kText32, -5, 0, s, 0xFFFF, {0, 0, 240, 29}, ref);
  bool inked = false;
  for (auto p : ref) inked |= p == 0xFFFF;
  TEST_ASSERT_TRUE(inked);
  const Rect a = {50, 10, 60, 7};
  for (auto& p : tile) p = 0x0841;
  drawText(kText32, -5, 0, s, 0xFFFF, a, tile);
  for (int y = 0; y < a.h; y++)
    TEST_ASSERT_EQUAL_MEMORY(&ref[(a.y + y) * 240 + a.x], &tile[y * a.w], a.w * 2);
  for (int i = a.w * a.h; i < (int)(sizeof tile / 2); i++) TEST_ASSERT_EQUAL_HEX16(0x0841, tile[i]);
  // Entirely outside: nothing written.
  for (auto& p : tile) p = 0x0841;
  drawText(kText32, 200, 40, s, 0xFFFF, a, tile);
  for (auto p : tile) TEST_ASSERT_EQUAL_HEX16(0x0841, p);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(width_known_strings);
  RUN_TEST(missing_glyph_zero_width);
  RUN_TEST(clip_inside_area);
  RUN_TEST(ip_fits_screen);
  return UNITY_END();
}
