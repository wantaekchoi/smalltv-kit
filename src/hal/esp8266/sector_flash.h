#pragma once
#include <stdint.h>
#include "flash_port.h"

// FlashPort over one 4 KiB flash sector at a flash byte address (sector aligned).
class SectorFlash : public FlashPort {
public:
  explicit SectorFlash(uint32_t sectorAddr) : addr_(sectorAddr) {}
  bool read(uint32_t word, uint32_t* out, uint32_t n) override;
  bool write(uint32_t word, const uint32_t* in, uint32_t n) override;
  bool erase() override;
private:
  uint32_t addr_;
};
