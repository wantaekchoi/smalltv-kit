#include <Arduino.h>
#include "sector_flash.h"

// Sector 0x3FA000 is unused by FS (_FS_end = 0x405F8000 -> flash 0x3F8000, exclusive, per
// boards/geekmagic_ultra/eagle.flash.4m2m.geekmagic_ultra.ld; 0x3F8000/0x3F9000 are the settings sectors),
// by the EEPROM library (_EEPROM_start = 0x405FB000) and by OTA staging (which lives
// below FS_start, flash 0x200000). See docs/adr/0003-recovery-and-boot-path.md.

static bool inRange(uint32_t word, uint32_t n) {
  return word <= FlashPort::kWords && n <= FlashPort::kWords - word;
}

bool SectorFlash::read(uint32_t word, uint32_t* out, uint32_t n) {
  if (!inRange(word, n)) return false;
  if (n == 0) return true;
  return ESP.flashRead(addr_ + 4u * word, out, 4u * n);
}

bool SectorFlash::write(uint32_t word, const uint32_t* in, uint32_t n) {
  if (!inRange(word, n)) return false;
  if (n == 0) return true;
  // The core writes the buffer as-is; it needs 4-byte aligned RAM, so copy in chunks
  // to an aligned stack buffer (the caller's pointer may live in flash/rodata).
  uint32_t buf[16];
  while (n) {
    uint32_t c = n < 16 ? n : 16;
    for (uint32_t i = 0; i < c; i++) buf[i] = in[i];
    if (!ESP.flashWrite(addr_ + 4u * word, buf, 4u * c)) return false;
    word += c; in += c; n -= c;
  }
  return true;
}

bool SectorFlash::erase() {
  return ESP.flashEraseSector(addr_ / 4096u);
}
