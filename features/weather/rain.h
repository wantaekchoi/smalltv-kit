#pragma once
#include <stdint.h>

// Chuva 12h rain rule: which hourly bars to draw and which sentence to show. The bars are the PoC's
// (smalltv-weather chuva12.h); the sentence is not (ADR-0009). test/data/rain_vectors.csv holds the answers.

static constexpr uint8_t kRainHours = 12, kRainNone = 255, kRainLimit = 50;
enum class RainMsg : uint8_t { Dry, From, None };   // "<clear>시간 비 없어요" / "<from>시부터 비" / "예보 없음"
// n bars, the first being the hour now under way; pct (kRainNone = that hour had no value: no bar) and local hour 0..23 of each. Past n: 0.
// clear: bars with a value from the front of the window, up to the first kRainNone.
// fromAt: index into hp of the From bar (0 otherwise), so the caller can read that hour's weather code.
struct RainView { uint8_t n; uint8_t pct[12]; uint8_t hour[12]; RainMsg msg; uint8_t from; uint8_t clear; uint8_t fromAt; };

// hp[0..hpN-1]: chance per hour from hpHour (local hour of the first bar, >= 24 = unknown: no bars).
// firstUtc: start of the first bar. nowUtc: the clock, 0 = not set. ageMin: minutes since the fetch (65535 = unknown).
// The window drops the bars whose hour has ended: (nowUtc - firstUtc) / 3600 of them, or ageMin/60 without a
// clock, so 12 h or older leaves no bars.
// Only the window decides: a bar >= 50 anywhere in it is From (the first such bar's hour); else
// clear > 0 is Dry, which claims just those hours; else None. clear counts hourly bars, not time left: the
// hour under way counts whole however little of it remains.
void rainView(const uint8_t* hp, uint8_t hpN, uint8_t hpHour, uint32_t firstUtc, uint32_t nowUtc, uint16_t ageMin, RainView* v);
// Bar height: maxH * pct / 100 (pct above 100 counts as 100), at least 2 px; kRainNone is 0.
int16_t rainBarHeight(uint8_t pct, int16_t maxH);

// WMO weather code (open-meteo weather_code) folded to the icon the forecast row draws. Order is the icon
// index in sprite_wx.h. 0 clear; 1, 2 some cloud; 3 overcast; 45, 48 fog; 51..67 drizzle, rain, freezing
// rain; 80..82 rain showers; 71..77, 85, 86 snow (grains, showers); 95..99 thunder; anything else None.
enum class WxIcon : uint8_t { Clear, Cloudy, Overcast, Fog, Rain, Shower, Snow, Thunder, None };
WxIcon wmoIcon(uint8_t code);
