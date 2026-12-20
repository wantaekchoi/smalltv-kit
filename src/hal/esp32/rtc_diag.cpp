// rtc_diag.h on ESP32 (src/net/rtc_diag.cpp is the ESP8266's): the ESP32-C2 has no RTC memory, so the record lives in
// .noinit DRAM, which survives a panic, a watchdog and a software reset and is lost on power-off (as RTC user memory is).
#include <esp_attr.h>
#include <esp_system.h>
#include "net/rtc_diag.h"

static DiagState g_state;
static __NOINIT_ATTR uint32_t g_img[rtcmap::kWords];

// esp_reset_reason in the ESP8266 rst_info numbers diag_ring.cpp and /api/diag read (0 power on, 1 hardware
// watchdog, 2 exception, 3 software watchdog, 4 software restart, 5 deep sleep, 6 external); 7 brownout, 8 other.
static uint32_t reason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: case ESP_RST_UNKNOWN: return 0;
    case ESP_RST_WDT: return 1;
    case ESP_RST_PANIC: return 2;
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: return 3;
    case ESP_RST_SW: return 4;
    case ESP_RST_DEEPSLEEP: return 5;
    case ESP_RST_EXT: return 6;
    case ESP_RST_BROWNOUT: return 7;
    default: return 8;
  }
}

void rtcDiagBegin() {
  bool ok = diagLoad(g_img, &g_state);
  diagBoot(&g_state, ok, reason(), 0, 0, 0);
  rtcDiagSave();
}
DiagState& rtcDiag() { return g_state; }
void rtcDiagSave() { diagStore(g_state, g_img); }
static void setBits(uint32_t* f, uint32_t bits) {
  if ((*f & bits) == bits) return;
  *f |= bits;
  rtcDiagSave();
}
void rtcDiagBootFlag(uint32_t bits) { setBits(&g_state.bootFlags, bits); }
void rtcDiagWifiFlag(uint32_t bits) { setBits(&g_state.wifiFlags, bits); }
