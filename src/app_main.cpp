#include <Arduino.h>
#include "app_main.h"
#include "app/normal.h"
#include "boot/boot_pins.h"
#include "boot/recovery.h"
#include "hal/esp8266/sector_flash.h"
#include "boot_ledger.h"
#include "board.h"

static constexpr uint32_t kLedgerSector = 0x3FA000;
static constexpr uint8_t kBacklightPin = board::Display::kBL;  // H1 (board.h); active-low on every board: HIGH = off, no PWM in T0

static SectorFlash g_flash(kLedgerSector);
static BootLedger g_ledger(g_flash);
static bool g_healthy = false;

// Steps 1-4 touch only boot/ and core/. Anything after the recovery decision is normal mode
// (src/app/, not locked). The ledger stays here: it belongs to the recovery path.
void appSetup() {
  bootPinsHigh();
  pinMode(kBacklightPin, OUTPUT);
  digitalWrite(kBacklightPin, HIGH);

  uint32_t boots = g_ledger.onBoot();
  if (boots >= BootLedger::kRecoveryAt) {
    g_ledger.markHealthy();  // header contract: before anything that can hang
    runRecovery();
  }

  normalSetup(boots);
}

void appLoop() {
  normalLoop();
  if (!g_healthy && millis() > 30000UL) {
    g_healthy = true;
    g_ledger.markHealthy();
  }
}
