#include "image_check.h"

// Magic 0xE9, then the little-endian entry address at bytes 4..7. Every ESP8266 image placed
// at flash 0x0 (eboot or the Espressif boot image) enters in IRAM 0x40100000..0x4010FFFF;
// ESP32 images, which share the magic, enter elsewhere (0x4008xxxx).
bool imageHeaderOk(const uint8_t* b, uint32_t n) {
  if (b == nullptr || n < 8 || b[0] != 0xE9) return false;
  const uint32_t entry = b[4] | (uint32_t)b[5] << 8 | (uint32_t)b[6] << 16 | (uint32_t)b[7] << 24;
  return entry >= 0x40100000u && entry <= 0x4010FFFFu;
}
