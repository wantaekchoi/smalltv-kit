#pragma once
#include <stdint.h>
#include "flash_port.h"

// Append-only boot counter on one flash sector. Words only go 1->0 at boot;
// the sector is erased from markHealthy(), and at boot only when it holds words that are not
// ours (another firmware's data, ADR-0014).
class BootLedger {
public:
  static constexpr uint32_t kBootMark = 0xB0070000u, kOkMark = 0x0C0C0000u, kEraseAt = 1000, kRecoveryAt = 3;
  explicit BootLedger(FlashPort& f) : f_(f) {}
  // Contract: when onBoot() says recovery, the recovery path must call markHealthy()
  // on entry; a full sector keeps returning recovery until it is erased there.
  uint32_t onBoot();     // appends BOOT, returns BOOTs since the last OK (this one included)
  void markHealthy();    // erases first if the sector is nearly full, then appends OK
private:
  FlashPort& f_;
};
