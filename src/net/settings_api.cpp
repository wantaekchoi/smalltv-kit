#include <Arduino.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "settings_api.h"
#include "json_esc.h"
#include "app/normal.h"
#include "rtc_diag.h"
#include "write_guard.h"
#include "face_rotate.h"   // rotateParse, rotateNames

static ESP8266WebServer* g_srv;
static SettingsStore* g_store;
static Settings* g_cur;
static void (*g_onSaved)();
static char* g_buf;   // lent by normal.cpp (its tile buffer, as diag_api): off the 4 KB loop stack

static void sendJson(int code, const char* body) { g_srv->send(code, "application/json", body); }
static void sendJsonP(int code, PGM_P body) { g_srv->send_P(code, PSTR("application/json"), body); }

static void sendErr(const char* field) {
  char b[40];
  snprintf_P(b, sizeof b, PSTR("{\"error\":\"%s\"}"), field);
  sendJson(400, b);
}

// Bounded copy; strncpy zero-fills the rest, so save()'s memcmp never sees stale bytes.
static bool takeStr(const char* name, char* dst, size_t cap) {
  const String& v = g_srv->arg(name);
  if (v.length() >= cap || strlen(v.c_str()) != v.length()) return false;   // too long or embedded NUL
  strncpy(dst, v.c_str(), cap);
  return true;
}

static bool takeE6(const char* name, int32_t* dst) {
  const String& v = g_srv->arg(name);
  const char* s = v.c_str();
  char* end = nullptr;
  errno = 0;
  long n = strtol(s, &end, 10);
  if (*s == 0 || *end != 0 || errno != 0 || strlen(s) != v.length()) return false;
  *dst = (int32_t)n;   // long is 32-bit here; range is settingsValidate's job
  return true;
}

// Whole decimal number in lo..hi (a trailing byte, sign-less empty or non-digit input is refused).
static bool takeU8(const char* name, uint8_t* dst, long lo, long hi) {
  const String& v = g_srv->arg(name);
  const char* s = v.c_str();
  char* end = nullptr;
  errno = 0;
  long n = strtol(s, &end, 10);
  if (*s == 0 || *end != 0 || errno != 0 || strlen(s) != v.length() || n < lo || n > hi) return false;
  *dst = (uint8_t)n;
  return true;
}

static void handleState() {
  char *b = g_buf, *tz = b + kStateB, *city = tz + sizeof(g_cur->tz) * 6, *faces = city + sizeof(g_cur->city) * 6;
  jsonEsc(tz, sizeof(g_cur->tz) * 6, g_cur->tz);       // sizes cover the worst case (\u00XX per byte)
  jsonEsc(city, sizeof(g_cur->city) * 6, g_cur->city);
  rotateNames(rotateFacesOf(*g_cur), faces, kFacesB);   // feature names (features.py NAME), nothing to escape
  int n = snprintf_P(b, kStateB,
      PSTR("{\"fw\":\"t5\",\"tz\":\"%s\",\"lat\":%ld,\"lon\":%ld,\"city\":\"%s\",\"bri\":%u,\"night_bri\":%u,\"night_from\":%u,\"night_to\":%u,\"rotate_min\":%u,\"h12\":%u,\"theme\":%u,\"rotate_faces\":\"%s\",\"seq\":%lu,\"slot\":%d,\"wifi\":\"%s\"}"),
      tz, (long)g_cur->latE6, (long)g_cur->lonE6, city, g_cur->bri, g_cur->nightBri, g_cur->nightFrom,
      g_cur->nightTo, g_cur->rotateMin, g_cur->h12, g_cur->theme, faces, (unsigned long)g_store->seq(), g_store->slot(),
      normalWifiName());
  if (n < 0 || (size_t)n >= kStateB) { sendJsonP(500, PSTR("{\"error\":\"overflow\"}")); return; }
  sendJson(200, b);
}

static void handleSettings() {
  if (denyWrite(*g_srv)) return;
  Settings s;
  memcpy(&s, g_cur, sizeof s);   // only the fields sent change
  s.rotateFaces = rotateFacesOf(s);   // saved under another face list: every face from now on
  s.facesHash = rotateHash();
  if (g_srv->hasArg("tz") && !takeStr("tz", s.tz, sizeof s.tz)) return sendErr("tz");
  if (g_srv->hasArg("lat") && !takeE6("lat", &s.latE6)) return sendErr("lat");
  if (g_srv->hasArg("lon") && !takeE6("lon", &s.lonE6)) return sendErr("lon");
  if (g_srv->hasArg("city") && !takeStr("city", s.city, sizeof s.city)) return sendErr("city");
  if (g_srv->hasArg("bri") && !takeU8("bri", &s.bri, 0, 255)) return sendErr("bri");
  if (g_srv->hasArg("night_bri") && !takeU8("night_bri", &s.nightBri, 0, 255)) return sendErr("night_bri");
  if (g_srv->hasArg("night_from") && !takeU8("night_from", &s.nightFrom, 0, 23)) return sendErr("night");
  if (g_srv->hasArg("night_to") && !takeU8("night_to", &s.nightTo, 0, 23)) return sendErr("night");
  if (g_srv->hasArg("rotate_min") && !takeU8("rotate_min", &s.rotateMin, 0, 255)) return sendErr("rotate_min");
  if (g_srv->hasArg("h12") && !takeU8("h12", &s.h12, 0, 1)) return sendErr("h12");
  if (g_srv->hasArg("theme") && !takeU8("theme", &s.theme, 0, 2)) return sendErr("theme");
  if (g_srv->hasArg("rotate_faces")) {   // kFaces names, comma-separated; "" = every face
    const String& v = g_srv->arg("rotate_faces");
    if (strlen(v.c_str()) != v.length() || !rotateParse(v.c_str(), &s.rotateFaces)) return sendErr("rotate_faces");
  }
  switch (settingsValidate(s)) {
    case SetErr::Tz: return sendErr("tz");
    case SetErr::Lat: return sendErr("lat");
    case SetErr::Lon: return sendErr("lon");
    case SetErr::City: return sendErr("city");
    case SetErr::Bri: return sendErr("bri");
    case SetErr::Night: return sendErr("night");
    case SetErr::Rotate: return sendErr("rotate_min");
    case SetErr::Theme: return sendErr("theme");
    case SetErr::Ok: break;
  }
  // save() writes when the value differs or no record exists yet; false then means flash failed.
  bool mustWrite = g_store->slot() < 0 || memcmp(&s, g_cur, sizeof s) != 0;
  bool saved = g_store->save(s);
  if (mustWrite && !saved) {
    rtcDiagBootFlag(rtcmap::kSettingsSaveFail);
    sendJsonP(500, PSTR("{\"error\":\"flash\"}")); return; }
  if (saved) { memcpy(g_cur, &s, sizeof s); g_onSaved(); }
  char b[48];
  snprintf_P(b, sizeof b, PSTR("{\"saved\":%s,\"seq\":%lu}"), saved ? "true" : "false", (unsigned long)g_store->seq());
  sendJson(200, b);
}

void settingsApiBegin(ESP8266WebServer& server, SettingsStore& store, Settings& cur, void (*onSaved)(), char* scratch) {
  g_srv = &server; g_store = &store; g_cur = &cur; g_onSaved = onSaved; g_buf = scratch;
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/settings", HTTP_POST, handleSettings);
}
