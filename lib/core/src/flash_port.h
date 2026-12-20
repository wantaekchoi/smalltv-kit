#pragma once
#include <stdint.h>

// One 4 KiB NOR flash sector, addressed in 32-bit words.
class FlashPort {
public:
  static constexpr uint32_t kWords = 1024;
  virtual ~FlashPort() {}
  virtual bool read(uint32_t word, uint32_t* out, uint32_t n) = 0;
  virtual bool write(uint32_t word, const uint32_t* in, uint32_t n) = 0;  // NOR: only 1->0
  virtual bool erase() = 0;                                               // all words 0xFFFFFFFF
};
