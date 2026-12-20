#pragma once
#include "diag_ring.h"
// DiagState in RTC user memory blocks 32..127 (rtcmap in diag_ring.h). Survives warm resets.
void rtcDiagBegin();   // load, then diagBoot() with this boot's rst_info
DiagState& rtcDiag();
void rtcDiagSave();
void rtcDiagBootFlag(uint32_t bits);   // set rtcmap boot / Wi-Fi flag bits, write if changed
void rtcDiagWifiFlag(uint32_t bits);
