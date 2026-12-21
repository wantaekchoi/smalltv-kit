#pragma once
#include <stdint.h>
#include <stddef.h>
#include <time.h>
#include <pgmspace.h>
#include "http_get.h"
#include "render.h"
#include "poll_sched.h"
#include "settings.h"
#include <ESP8266WebServer.h>

// /api/diag text a feature adds: add() appends at n; n past cap marks overflow (the reply becomes an error).
struct DiagOut {
  char* buf; size_t cap; int n;
  void add(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
  void addP(PGM_P fmt, ...);   // fmt in flash (PSTR): no .rodata, which is RAM on this chip
};
enum : uint8_t { kStatusOk, kStatusWarning, kStatusError };   // ESPHome's component status
enum : uint8_t { kShowNone, kShowOverlay, kShowTakeover };     // Feature::shows()

// Feature contract (docs/adr/0005-feature-modules.md), the board_api.h of features. A feature is one directory
// (features/<name>/, or any path) named in platformio.ini custom_features; tools/features.py builds its sources and
// writes the table kFeatures[] that the core walks. A feature with device code has feature.cpp, which defines one
// descriptor in flash, every field in order (nullptr for a hook it has none of):
//   SMALLTV_FEATURE(hello) = {"hello", begin, nullptr, nullptr, nullptr, diag, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, {0, 0, 0, 0}};
// The core knows no feature by name: it calls the hooks below in list order. Every hook may be nullptr.
struct Feature {
  char name[16];               // the directory name (in the descriptor, so in flash)
  void (*setup)();             // once, after the core's routes and before the server starts
  void (*loop)();              // every loop, off the network (place changed, hold lifted: set slot->waitMs = 0)
  // Polling: the core calls poll() when its schedule says (poll_sched.h: R1 backlight 0 or offline holds, R2 nothing of
  // it on screen and no takeover possible skips, R3 night stretches the wait ×4). poll returns ms to its next poll,
  // or 0 while its request is under way (core::httpStep not done yet): it alone is then called again every loop.
  uint32_t (*poll)();
  PollSlot* slot;              // the feature's own (RAM, 8 B): the core keeps the schedule in it; with poll
  void (*diag)(DiagOut& d);    // its "<name>_..." fields of /api/diag, each starting with ','
  uint8_t (*status)(const char** why);   // kStatus*, *why a short reason or nullptr: /api/diag "features"
  void (*frame)(Frame& f);     // its part of each frame drawn (Frame.data at its feature.json "frame" offset)
  // The screen. step: before each loop's draw; true = redraw everything. shows: kShowTakeover = takeover() draws the
  // whole screen (the screen file is not drawn, rotation holds); kShowOverlay = overlay() draws over every band of the
  // screen file and overlayBox is redrawn once a second (rotation holds too). The first feature that takes over wins.
  bool (*step)(uint32_t now);
  uint8_t (*shows)();
  void (*takeover)(uint32_t now, bool all);   // all: a redraw of everything was asked for
  void (*overlay)(Rect band, uint16_t* buf);
  Rect overlayBox;
};
#define SMALLTV_FEATURE(id) extern const Feature feature_##id PROGMEM; const Feature feature_##id PROGMEM

// Generated (tools/features.py, $BUILD_DIR/features_gen.cpp).
extern const Feature* const kFeatures[] PROGMEM;
extern const uint8_t kFeaturesN PROGMEM;
extern const uint8_t kFeatureComps[][2] PROGMEM;   // feature i's components: kComponents[first .. first + count)
inline uint8_t featureCount() { return pgm_read_byte(&kFeaturesN); }
// Descriptor i out of flash (the ESP8266 reads flash in whole words only), or one hook of it read on its own:
// featureFn(i, &Feature::loop).
inline const Feature* featurePtr(uint8_t i) { return (const Feature*)pgm_read_ptr(&kFeatures[i]); }
inline Feature featureAt(uint8_t i) {
  Feature f;
  memcpy_P(&f, featurePtr(i), sizeof f);
  return f;
}
template <class F> F featureFn(uint8_t i, F Feature::*m) { return (F)pgm_read_ptr(&(featurePtr(i)->*m)); }

// What the core gives features: plain functions (no Core object, no virtual calls). normal.cpp.
namespace core {
ESP8266WebServer& server();          // routes go under /api/<feature name>; writes pass write_guard.h
const Settings& settings();          // the system settings: place, tz, night hours, backlight
bool online();                       // Wi-Fi is up (WifiMode::Online)
const Screen& screen();              // the screen on the glass now (a face or the saved file): its src names
uint16_t* scratch();                 // the tile buffer, free outside a draw: a poll may lend it (scratchBytes long)
constexpr uint32_t scratchBytes() { return kTilePx * sizeof(uint16_t); }
void invalidate();                   // redraw the whole screen on the next loop
void push(Rect band, const uint16_t* px);   // a band straight to the glass (a feature that takes the screen)
uint32_t heapMin();                  // lowest free heap the loop has seen since boot
bool fsMounted();                    // LittleFS is mounted (the core mounts it at boot, never formats then)
bool fsWritable();                   // mounted, or formatted now when it was not (H3: only on a write the user asked for)
// Plain HTTP GET, from poll() only (one request at a time): httpStart, then httpStep every poll() turn until it
// gives the request back (done: code, head.size, n, heap; see http_get.h). The body (kHttpBodyMax + 1 bytes, e.g.
// scratch()) is written only in that last turn, so scratch may be lent to the display in between. host may end in
// ":port"; path writes "/..." when the request goes out. No turn waits longer than kHttpConnectMs (the connect).
void httpStart(const char* host, void (*path)(char* out, size_t cap), uint32_t limitMs);
const HttpGet* httpStep(char* body);
int16_t httpLast();         // the last request's code: 200, another status, or kHttp* < 0 (/api/diag http_last)
uint16_t httpConnFails();   // the shared client's failed connects since boot (/api/diag http_conn_fails)
constexpr time_t kTimeValidFrom = 1704067200;   // 2024-01-01T00:00:00Z; time() earlier = the clock was never set
}
