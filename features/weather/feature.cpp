// The weather feature's device part: the Open-Meteo poll over plain HTTP (docs/adr/0009-weather.md), its /api/diag
// fields and the forecast each frame shows.
#include <Arduino.h>
#include <string.h>
#include <time.h>
#include "feature_api.h"
#include "weather.h"
#include "weather_parse.h"

namespace {
// The whole request (DNS, connect, answer) in at most kWxLimitMs; no loop turn waits but the connect (http_get.h).
constexpr uint32_t kWxLimitMs = 10000;
constexpr uint32_t kEveryMs = 15UL * 60000UL;
constexpr uint8_t kBackoffMin[] = {2, 4, 8, 15};

Weather g_wx;    // last good forecast (loop keeps hpHour, firstUtc and ageMin current)
PollSlot g_slot;
uint32_t g_okMs, g_fails, g_bytes, g_firstUtc;
bool g_haveFor, g_everOk, g_shown, g_asking;
bool g_moved;              // the place changed since the request went out: its answer is dropped
const char* g_err = "none";
int32_t g_lat, g_lon;      // what the forecast is for
char g_tz[sizeof(Settings::tz)];

// The request path, written when it goes out: the place rounded to 0.01 degree (wxRequestPath, ADR-0010 2.9). The
// exact setting never leaves the device and goes to no log.
void path(char* out, size_t cap) {
  const Settings& s = core::settings();
  g_moved = false;
  wxRequestPath(out, (uint32_t)cap, s.latE6, s.lonE6);
}

// A finished request. nullptr = *wx updated; else the error name and *wx untouched.
const char* fetched(const HttpGet& r, char* body, Weather* wx) {
  if (r.code != 200) return r.code < 0 ? "net" : "http";
  if (r.head.size > (int32_t)kWxMax) { g_bytes = (uint32_t)r.head.size; return wxErrName(WxErr::TooBig); }   // refused unread
  g_bytes = r.n;
  Weather w = *wx;
  uint32_t first = 0;
  WxErr e = weatherParse(body, r.n, &w, &first);   // n > kWxMax is TooBig there
  if (e != WxErr::Ok) return wxErrName(e);
  *wx = w;
  g_firstUtc = first;
  return nullptr;
}

// When the core's schedule says: every 15 min, after a failure 2, 4, 8, then 15 min. A failure keeps the forecast.
uint32_t poll() {
  const Settings& s = core::settings();
  // ponytail: 0,0 means "not set" (settings default without LOC_*); a fix there would show nothing.
  if (!g_asking) {
    if (!s.latE6 && !s.lonE6) return kEveryMs;   // setting a place asks at once (tick)
    g_moved = false;   // here too: path() is not called when DNS or the connect fails
    core::httpStart("api.open-meteo.com", path, kWxLimitMs);
    g_asking = true;
  }
  char* body = (char*)core::scratch();   // lent: written only in the turn that finishes, parsed in it
  const HttpGet* r = core::httpStep(body);
  if (!r) return 0;
  g_asking = false;
  if (g_moved) return kEveryMs;   // the new place is asked at once (tick set waitMs 0)
  const char* err = fetched(*r, body, &g_wx);
  if (!err) { g_err = "ok"; g_fails = 0; g_okMs = millis(); g_everOk = true; return kEveryMs; }
  g_err = err;
  uint32_t wait = kBackoffMin[g_fails < 3 ? g_fails : 3] * 60000UL;
  g_fails++;
  return wait;
}

// Every loop: a new place or tz asks at once (a new place also drops the old forecast); hpHour (device-local hour of
// the first bar), firstUtc and ageMin kept current.
void tick() {
  const Settings& s = core::settings();
  Weather* wx = &g_wx;
  bool moved = s.latE6 != g_lat || s.lonE6 != g_lon;
  if (!g_haveFor || moved || strcmp(s.tz, g_tz) != 0) {
    if (moved) { wx->ok = false; g_moved = true; }   // a forecast for another place is wrong here
    g_haveFor = true; g_lat = s.latE6; g_lon = s.lonE6;
    memcpy(g_tz, s.tz, sizeof g_tz);
    g_slot.waitMs = 0; g_fails = 0;
  }
  if (wx->ok) {
    uint32_t age = (millis() - g_okMs) / 60000;
    wx->ageMin = age < 65534 ? (uint16_t)age : 65534;   // 65535 means "unknown" to the renderer
    time_t t = (time_t)g_firstUtc;
    struct tm tm;
    localtime_r(&t, &tm);
    wx->hpHour = (uint8_t)tm.tm_hour;   // device zone, so a tz change moves the labels at once
    wx->firstUtc = g_firstUtc;
    t = (time_t)(wx->day0Utc + 43200);   // noon of the place's first day: its weekday in any nearby zone
    localtime_r(&t, &tm);
    wx->dWday = (uint8_t)tm.tm_wday;
  }
  g_shown = wx->ok;
}

static_assert(core::scratchBytes() >= kWxMax + 1, "scratch holds the body");

void frame(Frame& f) { frameWx(f) = g_wx; }

// ok = a forecast is shown, age_s = seconds since the last good fetch (-1 = none), fails = failures in a row,
// err = last outcome ("none", "ok", "net", "http", or a parser name), bytes = body bytes of the last answer
// (Content-Length when it was refused unread). No place or city here: GET /api/state has them.
void diag(DiagOut& d) {
  int32_t age = g_everOk ? (int32_t)((millis() - g_okMs) / 1000) : -1;
  d.add(",\"wx_ok\":%d,\"wx_age_s\":%ld,\"wx_fails\":%lu,\"wx_err\":\"%s\",\"wx_bytes\":%lu",
        g_shown ? 1 : 0, (long)age, (unsigned long)g_fails, g_err, (unsigned long)g_bytes);
}

// Warning while the last fetch failed (the reason as wx_err).
uint8_t status(const char** why) {
  if (strcmp(g_err, "none") == 0 || strcmp(g_err, "ok") == 0) return kStatusOk;
  *why = g_err;
  return kStatusWarning;
}
}  // namespace

//                          name       setup    loop  poll  slot     diag  status  frame  step     shows    takeover overlay  overlayBox
SMALLTV_FEATURE(weather) = {"weather", nullptr, tick, poll, &g_slot, diag, status, frame, nullptr, nullptr, nullptr, nullptr, {0, 0, 0, 0}};
