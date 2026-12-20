#include "weather_parse.h"
#include "json_pool.h"
#include "rain.h"

const char* wxErrName(WxErr e) {
  switch (e) {
    case WxErr::Ok: return "ok";
    case WxErr::TooBig: return "too_big";
    case WxErr::Syntax: return "syntax";
    case WxErr::Missing: return "missing";
    case WxErr::Length: return "length";
    case WxErr::Range: return "range";
  }
  return "?";
}

namespace {
struct J { const char* js; const jsmntok_t* t; int r; };

// Token after the subtree that starts at i.
int skip(const J& j, int i) {
  int end = j.t[i].end;
  for (i++; i < j.r && j.t[i].start < end; i++) {}
  return i;
}

// Value token of key in the object at o; -1 if o is not an object or has no such key.
int get(const J& j, int o, const char* key) {
  if (o < 0 || j.t[o].type != JSMN_OBJECT) return -1;
  int i = o + 1;
  for (int p = 0; p < j.t[o].size; p++) {
    if (jsonIsStr(j.js, j.t, i, key)) return i + 1;
    i = skip(j, i + 1);
  }
  return -1;
}

// Array at a, or -1.
int arr(const J& j, int a) { return a >= 0 && j.t[a].type == JSMN_ARRAY ? a : -1; }

// The primitive null (jsonStructOk let only [0-9a-z+-.E] through, so a 4-letter word starting n is it
// or nonsense; nonsense like "nope" fails here as not null and later as not a number).
bool isNull(const J& j, int i) {
  const jsmntok_t& k = j.t[i];
  const char* p = j.js + k.start;
  return k.type == JSMN_PRIMITIVE && k.end - k.start == 4 && p[0] == 'n' && p[1] == 'u' && p[2] == 'l' && p[3] == 'l';
}

// "-?digits(.digits)?" -> tenths, rounded half away from zero; false for anything else or |v| > 10^5.
bool tenths(const J& j, int i, int32_t* v) {
  const jsmntok_t& k = j.t[i];
  if (k.type != JSMN_PRIMITIVE) return false;
  int p = k.start;
  bool neg = j.js[p] == '-';
  if (neg) p++;
  int32_t x = 0;
  int ip = 0, fp = 0;
  for (; p < k.end && j.js[p] >= '0' && j.js[p] <= '9'; p++, ip++) {
    if (ip >= 6) return false;
    x = x * 10 + (j.js[p] - '0');
  }
  if (ip == 0) return false;
  x *= 10;
  if (p < k.end && j.js[p] == '.') {
    for (p++; p < k.end && j.js[p] >= '0' && j.js[p] <= '9'; p++, fp++) {
      if (fp == 0) x += j.js[p] - '0';
      else if (fp == 1 && j.js[p] >= '5') x++;
    }
    if (fp == 0) return false;
  }
  if (p != k.end) return false;
  *v = neg ? -x : x;
  return true;
}

// Unsigned integer primitive (Unix seconds).
bool unixS(const J& j, int i, uint32_t* v) {
  const jsmntok_t& k = j.t[i];
  if (k.type != JSMN_PRIMITIVE || k.end - k.start < 1 || k.end - k.start > 10) return false;
  uint64_t x = 0;
  for (int p = k.start; p < k.end; p++) {
    char ch = j.js[p];
    if (ch < '0' || ch > '9') return false;
    x = x * 10 + (uint64_t)(ch - '0');
  }
  if (x > 0xFFFFFFFFu) return false;
  *v = (uint32_t)x;
  return true;
}

// Degrees at i in tenths, |t| < 100.
bool c10(const J& j, int i, int16_t* v) {
  int32_t t = 0;
  if (!tenths(j, i, &t) || t < -999 || t > 999) return false;
  *v = (int16_t)t;
  return true;
}

// daily.<key>[0] in tenths; kTempNone when the key, the value or the array is missing or null.
bool dayC10(const J& j, int daily, const char* key, int16_t* v) {
  int a = arr(j, get(j, daily, key));
  if (a < 0 || j.t[a].size < 1 || isNull(j, a + 1)) { *v = kTempNone; return true; }
  return c10(j, a + 1, v);
}

// Percentage at i: 0..100, or 255 for null. False if out of range or not a whole number.
bool pct(const J& j, int i, uint8_t* v) {
  if (isNull(j, i)) { *v = kRainNone; return true; }
  int32_t t = 0;
  if (!tenths(j, i, &t) || t < 0 || t > 1000 || t % 10) return false;
  *v = (uint8_t)(t / 10);
  return true;
}
// Element k of the array at a; -1 when a is -1 or too short.
int nth(const J& j, int a, int k) {
  if (a < 0 || k >= j.t[a].size) return -1;
  int i = a + 1;
  while (k--) i = skip(j, i);
  return i;
}

// WMO code at i: a whole 0..99, or kWmoNone for null (or i = -1).
bool wmo(const J& j, int i, uint8_t* v) {
  if (i < 0 || isNull(j, i)) { *v = kWmoNone; return true; }
  int32_t t = 0;
  if (!tenths(j, i, &t) || t < 0 || t > 990 || t % 10) return false;
  *v = (uint8_t)(t / 10);
  return true;
}

// Whole degrees at i, half away from zero, |t| < 100; kDegNone for null (or i = -1).
bool degAt(const J& j, int i, int8_t* v) {
  if (i < 0 || isNull(j, i)) { *v = kDegNone; return true; }
  int16_t t = 0;
  if (!c10(j, i, &t)) return false;
  *v = (int8_t)((t >= 0 ? t + 5 : t - 5) / 10);
  return true;
}
}  // namespace

WxErr weatherParse(const char* body, uint32_t n, Weather* out, uint32_t* firstUtc) {
  if (n > kWxMax) return WxErr::TooBig;
  int r = jsonParse(body, n);
  if (r == JSMN_ERROR_NOMEM) return WxErr::TooBig;
  const jsmntok_t* t = jsonPool();
  if (r < 1 || t[0].type != JSMN_OBJECT || !jsonStructOk(body, t, r)) return WxErr::Syntax;
  for (int p = 0; p < t[0].start; p++) if (body[p] > ' ') return WxErr::Syntax;
  for (uint32_t p = (uint32_t)t[0].end; p < n; p++) if (body[p] > ' ') return WxErr::Syntax;
  J j{body, t, r};

  int temp = get(j, get(j, 0, "current"), "temperature_2m");
  int hourly = get(j, 0, "hourly");
  int times = arr(j, get(j, hourly, "time"));
  int probs = arr(j, get(j, hourly, "precipitation_probability"));
  int codes = arr(j, get(j, hourly, "weather_code"));   // optional: no key = no codes
  int daily = get(j, 0, "daily");
  if (temp < 0 || times < 0 || probs < 0 || isNull(j, temp)) return WxErr::Missing;
  if (daily >= 0 && t[daily].type != JSMN_OBJECT) return WxErr::Missing;
  int hn = t[times].size;
  if (hn < 1 || hn > 12 || t[probs].size != hn || (codes >= 0 && t[codes].size != hn)) return WxErr::Length;
  int dt = arr(j, get(j, daily, "time")), dc = arr(j, get(j, daily, "weather_code"));   // days need both
  if (dt >= 0 && dc >= 0 && t[dc].size != t[dt].size) return WxErr::Length;

  Weather w = *out;
  if (!c10(j, temp, &w.tempC10) || !dayC10(j, daily, "temperature_2m_max", &w.tmaxC10) ||
      !dayC10(j, daily, "temperature_2m_min", &w.tminC10)) return WxErr::Range;
  uint32_t t0 = 0;
  for (int k = 0, a = times + 1, b = probs + 1; k < hn; k++, a = skip(j, a), b = skip(j, b)) {
    uint32_t tk = 0;
    if (!unixS(j, a, &tk)) return WxErr::Range;
    if (k == 0) t0 = tk;
    else if (tk != t0 + 3600u * (uint32_t)k) return WxErr::Range;   // hours must follow one another
    if (!pct(j, b, &w.hp[k]) || !wmo(j, nth(j, codes, k), &w.hc[k])) return WxErr::Range;
  }
  for (int k = hn; k < 12; k++) { w.hp[k] = kRainNone; w.hc[k] = kWmoNone; }
  int dn = dt >= 0 && dc >= 0 ? (t[dt].size < kWxDays ? t[dt].size : kWxDays) : 0;
  w.day0Utc = 0;
  if (dn && !unixS(j, dt + 1, &w.day0Utc)) return WxErr::Range;
  int dmax = arr(j, get(j, daily, "temperature_2m_max")), dmin = arr(j, get(j, daily, "temperature_2m_min"));
  for (int k = 0; k < kWxDays; k++) {
    w.dCode[k] = kWmoNone; w.dMax[k] = w.dMin[k] = kDegNone;
    if (k < dn && (!wmo(j, nth(j, dc, k), &w.dCode[k]) || !degAt(j, nth(j, dmax, k), &w.dMax[k]) ||
                   !degAt(j, nth(j, dmin, k), &w.dMin[k]))) return WxErr::Range;
  }
  w.dN = (uint8_t)dn;
  w.dWday = 0;
  w.ok = true;
  w.hpN = (uint8_t)hn;
  w.hpHour = 0;
  w.ageMin = 0;
  *out = w;
  *firstUtc = t0;
  return WxErr::Ok;
}

namespace {
struct Out { char* p; uint32_t cap, n; bool over; };
void put(Out& o, const char* s) { while (*s) { if (o.n + 1 < o.cap) o.p[o.n] = *s; else o.over = true; o.n++; s++; } }
void putDeg01(Out& o, int32_t e6) {
  uint32_t a = e6 < 0 ? 0u - (uint32_t)e6 : (uint32_t)e6;
  uint32_t h = (a + 5000) / 10000;   // hundredths of a degree, half away from zero
  char b[12];
  int i = 0;
  b[i++] = (char)('0' + h % 10); h /= 10;
  b[i++] = (char)('0' + h % 10); h /= 10;
  b[i++] = '.';
  do { b[i++] = (char)('0' + h % 10); h /= 10; } while (h);
  if (e6 < 0 && (a + 5000) / 10000) b[i++] = '-';
  char t[12];
  for (int k = 0; k < i; k++) t[k] = b[i - 1 - k];
  t[i] = 0;
  put(o, t);
}
}  // namespace

uint32_t wxRequestPath(char* out, uint32_t cap, int32_t latE6, int32_t lonE6) {
  Out o{out, cap, 0, false};
  put(o, "/v1/forecast?latitude=");
  putDeg01(o, latE6);
  put(o, "&longitude=");
  putDeg01(o, lonE6);
  put(o, "&current=temperature_2m"
         "&hourly=precipitation_probability,weather_code&daily=weather_code,temperature_2m_max,temperature_2m_min"
         "&forecast_hours=12"
         "&forecast_days=6&timezone=auto&timeformat=unixtime");
  if (o.over || !cap) { if (cap) out[0] = 0; return 0; }
  out[o.n] = 0;
  return o.n;
}
