#pragma once
#include <stdint.h>

// IEEE 802.3 CRC-32 (reflected, poly 0xEDB88320). crc32("123456789") == 0xCBF43926.
uint32_t crc32(const uint8_t* p, uint32_t n);
// crc32 of (what gave crc) + p[0, n): zlib.crc32(data, crc) chaining; crc32Add(0, p, n) == crc32(p, n).
uint32_t crc32Add(uint32_t crc, const uint8_t* p, uint32_t n);
