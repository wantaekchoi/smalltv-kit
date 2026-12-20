#include <Arduino.h>
#include <user_interface.h>
#include "boot_pins.h"

void bootPinsHigh() {
  // Latch HIGH before switching to output so the pins never glitch LOW.
  digitalWrite(0, HIGH);
  digitalWrite(2, HIGH);
  pinMode(0, OUTPUT);
  pinMode(2, OUTPUT);
  delayMicroseconds(10);
}

// Runs from the exception handler before the restart. Pins only, no flash writes.
extern "C" void custom_crash_callback(struct rst_info*, uint32_t, uint32_t) {
  bootPinsHigh();
}
