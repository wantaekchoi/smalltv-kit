#pragma once
#include "render.h"

// Weather feature (docs/adr/0005-feature-modules.md): the Open-Meteo forecast (feature.cpp polls it, docs/adr/0009-weather.md)
// and the Chuva 12h components datetemp, rainmsg, rainbars, status, forecast (weather_render.cpp: y only, full width,
// the fixed PoC palette), and the 날씨 face (face.json, the default screen).
// Forecast as fetched. hp: chance per hour (255 = no value) from local hour hpHour;
// tempC10, tmaxC10, tminC10 (today's high and low) in tenths of a degree, kTempNone = no value;
// ageMin minutes since the fetch (65535 = unknown); firstUtc start of the first bar in Unix seconds.
// hc: WMO weather code per hour, as hp (kWmoNone = no value). Days: dN (0..kWxDays) from local midnight day0Utc,
// day 0 a dWday (0 = Sunday, set by the caller like hpHour); dCode WMO code, dMax/dMin whole degrees (kDegNone = no value).
static constexpr int16_t kTempNone = -32768;
static constexpr uint8_t kWxDays = 6, kWmoNone = 255;
static constexpr int8_t kDegNone = -128;
struct Weather { bool ok; uint8_t hp[12]; uint8_t hpN; uint8_t hpHour; int16_t tempC10; uint16_t ageMin;
                 int16_t tmaxC10, tminC10; uint32_t firstUtc;
                 uint8_t hc[12]; uint8_t dN, dWday; uint8_t dCode[kWxDays]; int8_t dMax[kWxDays], dMin[kWxDays]; uint32_t day0Utc; };
static_assert(sizeof(Weather) == 64, "feature.json \"frame\" is its size in Frame.data");

// The forecast in a frame (Frame.data at the offset tools/features.py gave this feature).
extern const uint8_t kFrameOff_weather PROGMEM;
inline Weather& frameWx(Frame& f) { return *reinterpret_cast<Weather*>(f.data + pgm_read_byte(&kFrameOff_weather)); }
inline const Weather& frameWx(const Frame& f) { return *reinterpret_cast<const Weather*>(f.data + pgm_read_byte(&kFrameOff_weather)); }
