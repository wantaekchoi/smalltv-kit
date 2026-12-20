#pragma once
#include <stdint.h>
#include "weather.h"
#include "http_body.h"

// Open-Meteo forecast reader (docs/adr/0009-weather.md). Pure code: no libc, no allocation.
// Reads current.temperature_2m, hourly.time + hourly.precipitation_probability (1..12 hours, one hour
// apart, 0..100 or null), daily.temperature_2m_max[0] and _min[0] (|t| < 100; missing or null, or no daily
// key at all, = kTempNone, not a failure; a daily that is not an object fails).
// Optional: hourly.weather_code (as many as hourly.time; null = kWmoNone), and the days: daily.time with
// daily.weather_code (same length; either missing = no days), first kWxDays kept, each day's
// temperature_2m_max/_min in whole degrees (missing, short or null = kDegNone).
// A null hour is that bar only (255); anything else odd fails the whole response.
enum class WxErr : uint8_t { Ok, TooBig, Syntax, Missing, Length, Range };
static constexpr uint32_t kWxMax = kHttpBodyMax;   // a forecast is one HTTP body
// body need not be 0-terminated. On Ok: out->ok, hp, hc, hpN, tempC10, tmaxC10, tminC10, dN, dCode, dMax, dMin,
// day0Utc set; hpHour, dWday and ageMin 0
// (the caller turns *firstUtc, hourly.time[0] in Unix seconds, into the device's local hour).
// On failure *out and *firstUtc are left untouched.
WxErr weatherParse(const char* body, uint32_t n, Weather* out, uint32_t* firstUtc);
// Short name for /api/diag: "ok", "too_big", "syntax", "missing", "length", "range".
const char* wxErrName(WxErr e);

// The request path for the place (ADR-0010 2.9: Open-Meteo sees the place rounded, never the exact setting):
// each coordinate in micro-degrees rounded to 0.01 degree (about 1.1 km; halves away from zero; -0.004 is "0.00", not
// "-0.00") and written with two decimals. Returns the length, or 0 when cap is too small (the longest is 248 B).
uint32_t wxRequestPath(char* out, uint32_t cap, int32_t latE6, int32_t lonE6);
