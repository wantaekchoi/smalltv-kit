#include <Arduino.h>
#include <user_interface.h>
#include "rtc_diag.h"

static DiagState g_state;
static uint32_t g_img[rtcmap::kWords];   // static: saves run from Wi-Fi event callbacks too

void rtcDiagBegin() {
  bool ok = ESP.rtcUserMemoryRead(rtcmap::kBlock, g_img, sizeof g_img) && diagLoad(g_img, &g_state);
  const rst_info* ri = ESP.getResetInfoPtr();
  diagBoot(&g_state, ok, ri->reason, ri->exccause, ri->epc1, ri->excvaddr);
  rtcDiagSave();
}

DiagState& rtcDiag() { return g_state; }

void rtcDiagSave() {
  diagStore(g_state, g_img);
  ESP.rtcUserMemoryWrite(rtcmap::kBlock, g_img, sizeof g_img);
}

static void setBits(uint32_t* f, uint32_t bits) {
  if ((*f & bits) == bits) return;
  *f |= bits;
  rtcDiagSave();
}
void rtcDiagBootFlag(uint32_t bits) { setBits(&g_state.bootFlags, bits); }
void rtcDiagWifiFlag(uint32_t bits) { setBits(&g_state.wifiFlags, bits); }
