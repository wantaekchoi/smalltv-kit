#include <unity.h>
#include "frame_ring.h"

void setUp() {}
void tearDown() {}

void empty_ring() {
  FrameRing<4> r;
  TEST_ASSERT_EQUAL_UINT32(0, r.seq);
  TEST_ASSERT_EQUAL_UINT32(0, r.size());
}
// Units of 256 cycles; past 0xFFFF (105 ms at 160 MHz) it sticks at 0xFFFF, never wraps to a small number.
void cost_saturates() {
  FrameCost c = frameCost(256 * 3 + 255, 0xFFFF * 256u, 0xFFFFFFFFu, 70000, 300, 300, 70000);
  TEST_ASSERT_EQUAL_UINT16(3, c.step);
  TEST_ASSERT_EQUAL_UINT16(0xFFFF, c.draw);
  TEST_ASSERT_EQUAL_UINT16(0xFFFF, c.push);
  TEST_ASSERT_EQUAL_UINT16(0xFFFF, c.px);
  TEST_ASSERT_EQUAL_UINT8(255, c.bands);
  TEST_ASSERT_EQUAL_UINT8(255, c.rects);
  TEST_ASSERT_EQUAL_UINT16(0xFFFF, c.dtMs);
  FrameCost d = frameCost(0, 0, 0, 57600, 15, 1, 100);
  TEST_ASSERT_EQUAL_UINT16(57600, d.px);
  TEST_ASSERT_EQUAL_UINT8(15, d.bands);
  TEST_ASSERT_EQUAL_UINT16(100, d.dtMs);
}
// at(s) is the frame numbered s (0 = the first pushed); the ring keeps the last N, oldest first.
void push_wraps_and_numbers() {
  FrameRing<3> r;
  for (uint16_t i = 0; i < 5; i++) r.push(frameCost(0, 0, 0, i, 0, 0, 0));
  TEST_ASSERT_EQUAL_UINT32(5, r.seq);
  TEST_ASSERT_EQUAL_UINT32(3, r.size());
  TEST_ASSERT_EQUAL_UINT32(2, r.first());
  for (uint32_t s = r.first(); s < r.seq; s++) TEST_ASSERT_EQUAL_UINT16(s, r.at(s).px);
}
void partly_filled() {
  FrameRing<3> r;
  r.push(frameCost(0, 0, 0, 7, 0, 0, 0));
  TEST_ASSERT_EQUAL_UINT32(1, r.size());
  TEST_ASSERT_EQUAL_UINT32(0, r.first());
  TEST_ASSERT_EQUAL_UINT16(7, r.at(0).px);
}
// A new face starts the ring over: none of the old face's frames are left, numbering restarts at 0.
void clear_starts_over() {
  FrameRing<3> r;
  for (uint16_t i = 0; i < 5; i++) r.push(frameCost(0, 0, 0, i, 0, 0, 0));
  r.clear();
  TEST_ASSERT_EQUAL_UINT32(0, r.seq);
  TEST_ASSERT_EQUAL_UINT32(0, r.size());
  r.push(frameCost(0, 0, 0, 9, 0, 0, 0));
  TEST_ASSERT_EQUAL_UINT32(1, r.size());
  TEST_ASSERT_EQUAL_UINT16(9, r.at(r.first()).px);
}
void entry_is_12_bytes() { TEST_ASSERT_EQUAL_UINT32(12, sizeof(FrameCost)); }

int main() {
  UNITY_BEGIN();
  RUN_TEST(empty_ring);
  RUN_TEST(cost_saturates);
  RUN_TEST(push_wraps_and_numbers);
  RUN_TEST(partly_filled);
  RUN_TEST(clear_starts_over);
  RUN_TEST(entry_is_12_bytes);
  return UNITY_END();
}
