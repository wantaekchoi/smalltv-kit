#include "file_sector.h"

bool FileSector::read(uint32_t word, uint32_t* out, uint32_t n) {
  if (word > kWords || n > kWords - word) return false;
  for (uint32_t i = 0; i < n; i++) out[i] = 0xFFFFFFFFu;
  return fs_.read(path_, word * 4, (uint8_t*)out, n * 4) != -2;
}

bool FileSector::write(uint32_t word, const uint32_t* in, uint32_t n) {
  if (word != 0 || n > kWords) return false;
  return fs_.write(tmp_, (const uint8_t*)in, n * 4) && fs_.rename(tmp_, path_);
}
