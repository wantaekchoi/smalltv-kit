#include <unity.h>
#include "image_check.h"

void setUp() {}
void tearDown() {}

// First 8 bytes of our firmware.bin and of the PoC smalltv-pomodoro.ino.bin (entry in IRAM).
void header_accepts_raw() {
  uint8_t ours[8]={0xE9,0x02,0x02,0x40,0x80,0xF4,0x10,0x40}; TEST_ASSERT_TRUE(imageHeaderOk(ours,8));
  uint8_t poc[8] ={0xE9,0x02,0x03,0x40,0x80,0xF4,0x10,0x40}; TEST_ASSERT_TRUE(imageHeaderOk(poc,8));
}
// ESP32 app images also start with 0xE9 but enter at 0x4008xxxx.
void header_rejects_esp32_entry() { uint8_t b[8]={0xE9,0x02,0x02,0x40,0x00,0x00,0x08,0x40}; TEST_ASSERT_FALSE(imageHeaderOk(b,8)); }
void header_rejects_7_bytes() { uint8_t b[8]={0xE9,0x02,0x02,0x40,0x80,0xF4,0x10,0x40}; TEST_ASSERT_FALSE(imageHeaderOk(b,7)); }
void header_rejects_gzip()  { uint8_t b[4]={0x1f,0x8b,0x08,0x00}; TEST_ASSERT_FALSE(imageHeaderOk(b,4)); }
void header_rejects_short() { uint8_t b[1]={0xE9}; TEST_ASSERT_FALSE(imageHeaderOk(b,1)); TEST_ASSERT_FALSE(imageHeaderOk(b,0)); }
void header_rejects_other() { uint8_t b[4]={0x00,0,0,0}; TEST_ASSERT_FALSE(imageHeaderOk(b,4)); }

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(header_accepts_raw);
  RUN_TEST(header_rejects_gzip);
  RUN_TEST(header_rejects_short);
  RUN_TEST(header_rejects_other);
  RUN_TEST(header_rejects_esp32_entry);
  RUN_TEST(header_rejects_7_bytes);
  return UNITY_END();
}
