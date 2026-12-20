#include <unity.h>
#include "qr_render.h"

void setUp() {}
void tearDown() {}

// 10x2 bitmap, stride 2: pixels (0,0), (9,0) and (1,1) set.
static const uint8_t kBits[4] = {0x80, 0x40, 0x40, 0x00};
static uint16_t g_buf[16];

static void test_bits_and_outside_white() {
  qrRender(kBits, 10, 2, Rect{0, 0, 12, 1}, g_buf);
  TEST_ASSERT_EQUAL_HEX16(0x0000, g_buf[0]);
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, g_buf[1]);
  TEST_ASSERT_EQUAL_HEX16(0x0000, g_buf[9]);    // second byte, MSB+1
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, g_buf[10]);   // past w
  qrRender(kBits, 10, 2, Rect{0, 1, 3, 2}, g_buf);
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, g_buf[0]);
  TEST_ASSERT_EQUAL_HEX16(0x0000, g_buf[1]);    // (1,1)
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, g_buf[3 + 1]); // row 2: past h
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_bits_and_outside_white);
  return UNITY_END();
}
