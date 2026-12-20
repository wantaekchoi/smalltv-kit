#include <unity.h>
#include "fake_flash.h"

void setUp() {}
void tearDown() {}

void nor_write_only_clears_bits() {
  FakeFlash f; uint32_t a = 0x0F0F0000, b = 0xFFFF00FF, r = 0;
  TEST_ASSERT_TRUE(f.write(5, &a, 1)); TEST_ASSERT_TRUE(f.write(5, &b, 1));
  TEST_ASSERT_TRUE(f.read(5, &r, 1));
  TEST_ASSERT_EQUAL_HEX32(0x0F0F0000, r);
}
void erase_sets_all_ones() {
  FakeFlash f; uint32_t z = 0, r = 0; TEST_ASSERT_TRUE(f.write(0, &z, 1));
  TEST_ASSERT_TRUE(f.erase());
  TEST_ASSERT_TRUE(f.read(0, &r, 1));
  TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFF, r);
}
void interrupted_erase_keeps_tail() {
  FakeFlash f; uint32_t z = 0, r = 0; TEST_ASSERT_TRUE(f.write(1000, &z, 1)); f.failNextEraseAfter(10);
  TEST_ASSERT_FALSE(f.erase());
  TEST_ASSERT_TRUE(f.read(1000, &r, 1)); TEST_ASSERT_EQUAL_HEX32(0, r);
  TEST_ASSERT_TRUE(f.read(3, &r, 1)); TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFF, r);
}
void torn_write_keeps_masked_bits() {
  FakeFlash f; uint32_t v = 0, r = 0; f.tearNextWrite(0x000000F0);
  TEST_ASSERT_TRUE(f.write(7, &v, 1)); TEST_ASSERT_TRUE(f.read(7, &r, 1));
  TEST_ASSERT_EQUAL_HEX32(0x000000F0, r);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(nor_write_only_clears_bits);
  RUN_TEST(erase_sets_all_ones);
  RUN_TEST(interrupted_erase_keeps_tail);
  RUN_TEST(torn_write_keeps_masked_bits);
  return UNITY_END();
}
