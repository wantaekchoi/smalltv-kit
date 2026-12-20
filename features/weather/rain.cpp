#include "rain.h"

void rainView(const uint8_t* hp, uint8_t hpN, uint8_t hpHour, uint32_t firstUtc, uint32_t nowUtc, uint16_t ageMin, RainView* v) {
  for (uint8_t i = 0; i < kRainHours; i++) v->pct[i] = v->hour[i] = 0;
  v->n = 0;
  v->from = 0;
  v->clear = 0;
  v->fromAt = 0;
  int8_t hot = -1;   // first window bar at or over the limit
  if (hp && hpHour < 24) {
    uint8_t end = hpN < kRainHours ? hpN : kRainHours;
    uint32_t gone = nowUtc ? (nowUtc > firstUtc ? (nowUtc - firstUtc) / 3600 : 0) : ageMin == 0xFFFF ? 0 : ageMin / 60;
    for (uint32_t i = gone; i < end; i++) {
      uint8_t p = hp[i] == kRainNone || hp[i] <= 100 ? hp[i] : 100;
      if (hot < 0 && p != kRainNone && p >= kRainLimit) { hot = (int8_t)v->n; v->fromAt = (uint8_t)i; }
      v->pct[v->n] = p;
      v->hour[v->n] = (uint8_t)((hpHour + i) % 24);
      v->n++;
    }
  }
  while (v->clear < v->n && v->pct[v->clear] != kRainNone) v->clear++;
  v->msg = v->clear ? RainMsg::Dry : RainMsg::None;
  if (hot < 0) return;
  v->msg = RainMsg::From;
  v->from = v->hour[hot];
}

int16_t rainBarHeight(uint8_t pct, int16_t maxH) {
  if (pct == kRainNone) return 0;
  int16_t h = (int16_t)(maxH * (pct > 100 ? 100 : pct) / 100);
  return h < 2 ? 2 : h;
}

WxIcon wmoIcon(uint8_t c) {
  if (c == 0) return WxIcon::Clear;
  if (c <= 2) return WxIcon::Cloudy;
  if (c == 3) return WxIcon::Overcast;
  if (c == 45 || c == 48) return WxIcon::Fog;
  if (c >= 51 && c <= 67) return WxIcon::Rain;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return WxIcon::Snow;
  if (c >= 80 && c <= 82) return WxIcon::Shower;
  if (c >= 95 && c <= 99) return WxIcon::Thunder;
  return WxIcon::None;
}
