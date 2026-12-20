#pragma once
// The five fixed data scenarios (values from test_chuva's "chuva" state: 2026-10-20, 23.4 degrees, high 27, low 18;
// five forecast days from that Tuesday).
// Shared by the wasm API and the native golden dump so both render the same Frame.
#include "render.h"
#include "weather.h"

inline Frame scenarioFrame(int scenario, uint8_t hh, uint8_t mm) {
  static const uint8_t rain[12] = {0, 0, 10, 20, 30, 40, 60, 80, 90, 70, 50, 30};
  Frame f = {};
  f.timeValid = true; f.hh = hh; f.mm = mm; f.mon = 10; f.mday = 20; f.wday = 2;
  frameWx(f).ok = true; frameWx(f).tempC10 = 234; frameWx(f).hpN = 12; frameWx(f).hpHour = hh; frameWx(f).ageMin = 20;
  frameWx(f).tmaxC10 = 270; frameWx(f).tminC10 = 180;
  static const uint8_t code[5] = {61, 3, 0, 71, 2};   // Tue..Sat: rain, overcast, clear, snow, some cloud
  static const int8_t hi[5] = {27, 22, 24, 3, 6}, lo[5] = {18, 15, 12, -2, -1};
  frameWx(f).dN = 5; frameWx(f).dWday = 2;
  for (int i = 0; i < 5; i++) { frameWx(f).dCode[i] = code[i]; frameWx(f).dMax[i] = hi[i]; frameWx(f).dMin[i] = lo[i]; }
  if (scenario == 1) { frameWx(f).ageMin = 0; return f; }   // sunny: hp all 0
  for (int i = 0; i < 12; i++) frameWx(f).hp[i] = rain[i];
  if (scenario == 2) f.wifiLost = true;
  if (scenario == 3) f.timeValid = false;
  if (scenario == 4) frameWx(f).ageMin = 195;
  return f;                                                              // 0: rainy day
}
