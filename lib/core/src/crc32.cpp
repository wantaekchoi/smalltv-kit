#include "crc32.h"

uint32_t crc32(const uint8_t* p, uint32_t n) { return crc32Add(0, p, n); }

uint32_t crc32Add(uint32_t crc, const uint8_t* p, uint32_t n) {
  uint32_t c = ~crc;
  for (uint32_t i = 0; i < n; i++) {
    c ^= p[i];
    for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
  }
  return ~c;
}
