// Simulator (spec 5, research 04 plan A): lib/transit's flight plan, face rotation and night rule on a virtual clock.
// The device glue that cannot leave the device (src/app/normal.cpp frameAt, displayLoop, rotateLoop, flightLoop;
// features/weather/feature.cpp's after-fetch fields) is redone here in a few lines with the same lib/core calls; the clock
// and the data come from the caller. No device code changes. Built into renderer.wasm (scripts/build_wasm.sh) and
// natively for the byte golden (scripts/sim_golden.sh, tools/sim_dump.cpp), which must agree.
// ponytail: a second copy of frameAt/displayLoop; the golden pins native = wasm, not sim = device. If they drift,
// move the frame assembly into lib/core (research 04 plan B).
#include <stdint.h>
#include "face_rotate.h"
#include "bundle.h"
#include "flight_render.h"
#include "screen_file.h"
#include "settings.h"
#include "weather_parse.h"

static constexpr uint32_t kTimeValidFrom = 1704067200;   // normal.cpp: earlier = never synced
static constexpr uint32_t kMaxSteps = 7 * 86400;          // one call never runs more than a week of 1 s steps

static char g_buf[kWxMax + 1];   // JSON in: a screen file, a forecast or a relay answer
static Screen g_user, g_face;    // user: the saved screen (rotation off) or the caller's; face: the built-in turned to
static Settings g_set = {"KST-9", 0, 0, "", 160, 40, 23, 7, 0, 0, kThemeNone, 0, 0};   // settingsDefaults without a place (rotateFaces 0: every face); theme: sim_theme
static FaceRotate g_rot;
static FlightPlan g_fp;
static Weather g_wx;
static uint32_t g_firstUtc, g_okMs, g_ms, g_utc, g_turns;
static int32_t g_tz;
static bool g_started, g_held, g_night;
static uint8_t g_bl;
static uint16_t g_px[240 * 240];

static uint32_t strLen(const char* s) { uint32_t n = 0; while (s[n]) n++; return n; }
static uint8_t localHour(uint32_t utc) { return (uint8_t)((((int64_t)utc + g_tz) / 3600) % 24); }
static uint8_t localWday(uint32_t utc) { return (uint8_t)((((int64_t)utc + g_tz) / 86400 + 4) % 7); }   // 1970-01-01 was a Thursday

// One second of the device's loop: flightLoop's hold, displayLoop's g_fp.step, rotateLoop.
static void tick(uint32_t utc, uint32_t ms) {
  bool tv = utc >= kTimeValidFrom;
  uint8_t hour = tv ? localHour(utc) : 0;
  bool hold = settingsNight(g_set, tv, hour) || settingsBacklight(g_set, tv, hour) == 0;   // the transit feature's tick
  if (hold && !g_held) g_fp = FlightPlan();
  g_held = hold;
  g_fp.step(ms, g_held);
  g_night = settingsNight(g_set, tv, hour);
  g_bl = settingsBacklight(g_set, tv, hour);
  if (g_rot.step(ms, g_set.rotateMin, g_fp.mode != FlightMode::Clock || g_night, g_set.rotateFaces)) {
    g_turns++;
    if (g_rot.face >= 0) screenParse(kFaces[g_rot.face].json, strLen(kFaces[g_rot.face].json), &g_face);
  }
  g_utc = utc; g_ms = ms; g_started = true;
}

// frameAt + weatherLoop's ageMin/hpHour/dWday, with civil-from-days for the date (fixed zone offset, no DST).
static Frame frame() {
  Frame f{};
  frameWx(f) = g_wx;
  f.ms = g_ms;
  f.h12 = g_set.h12 != 0;   // 24-hour here: the storyboard resolves inheriting clocks before it sends a screen
  if (frameWx(f).ok) {
    uint32_t age = (g_ms - g_okMs) / 60000;
    frameWx(f).ageMin = age < 65534 ? (uint16_t)age : 65534;
    frameWx(f).hpHour = localHour(g_firstUtc);
    frameWx(f).firstUtc = g_firstUtc;
    frameWx(f).dWday = localWday(frameWx(f).day0Utc + 43200);
  }
  if (g_utc < kTimeValidFrom) return f;
  int64_t local = (int64_t)g_utc + g_tz, days = local / 86400 + 719468;
  uint32_t doe = (uint32_t)(days % 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  f.timeValid = true; f.nowUtc = g_utc;
  f.hh = (uint8_t)(local / 3600 % 24); f.mm = (uint8_t)(local / 60 % 60);
  f.mday = (uint8_t)(doy - (153 * mp + 2) / 5 + 1); f.mon = (uint8_t)(mp < 10 ? mp + 3 : mp - 9);
  f.wday = localWday(g_utc);
  return f;
}

extern "C" {
char* sim_buf() { return g_buf; }

// The saved screen (shown with rotation off, or always when sim_draw(1)). Returns ScrErr; a bad file keeps the last.
int sim_screen(uint32_t n) {
  Screen s;
  ScrErr e = screenParse(g_buf, n < sizeof g_buf ? n : sizeof g_buf, &s);
  if (e == ScrErr::Ok) g_user = s;
  return (int)e;
}

// A forecast arrives now (Open-Meteo JSON). Returns WxErr; a bad one keeps the last.
int sim_weather(uint32_t n) {
  Weather w{};
  uint32_t first = 0;
  WxErr e = weatherParse(g_buf, n, &w, &first);
  if (e == WxErr::Ok) { g_wx = w; g_firstUtc = first; g_okMs = g_ms; }
  return (int)e;
}

// A relay bundle (GET /t, an area of version 1) arrives at simMs (call sim_step to simMs first); its aircraft feed the
// plan, pathless. Returns the row count, -1 for a bad body, -2 when held (night, backlight off): the device does not
// poll then, so nothing arrives.
int sim_fix(uint32_t n, uint32_t simMs) {
  if (g_held) return -2;
  FlightFix fx[kAirMax];
  BundleOut o{};
  int k = bundleParse(g_buf, n, 1, simMs, nullptr, fx, kAirMax, &o);
  if (k >= 0) g_fp.onFix(fx, o.fxN, simMs, FlightPath{0, 0, 0, true}, o.ageS * 1000);
  return k < 0 ? -1 : k;
}

// The system settings the simulator reads (spec 8): backlight by day and at night, night hours, rotation minutes.
void sim_set(int bri, int nightBri, int nightFrom, int nightTo, int rotateMin) {
  g_set.bri = (uint8_t)bri; g_set.nightBri = (uint8_t)nightBri;
  g_set.nightFrom = (uint8_t)nightFrom; g_set.nightTo = (uint8_t)nightTo; g_set.rotateMin = (uint8_t)rotateMin;
}

// The theme (Settings.theme, render.h): 0 auto (06:00 to 18:00 here: no place), 1 dark, 2 light. Not called: the look
// from before themes (the goldens).
void sim_theme(int t) { g_set.theme = (uint8_t)t; uiTheme(g_set.theme); }

// Power-on: no target, rotation not yet started, clock at 0. Data (screen, forecast) and settings stay.
void sim_reset() {
  g_rot = FaceRotate(); g_fp = FlightPlan();
  g_ms = g_utc = g_okMs = g_turns = 0;
  g_started = g_held = g_night = false;
}

// Moves the virtual clock to simMs (utc: the Unix second at simMs, tz: seconds east of UTC) in 1 s steps, as the
// device checks once a second, so x3600 gives the same states as x1. Backwards = one step at simMs (sim_reset first).
// Returns mode (0 clock, 1 preview, 2 flight) | night << 4 | held << 5 | (face + 1) << 6 (face: kFaces, -1 the saved screen).
int sim_step(uint32_t utc, int32_t tz, uint32_t simMs) {
  g_tz = tz;
  if (g_started && simMs > g_ms) {
    uint32_t n = 0;
    for (uint32_t t = g_ms + 1000; t < simMs && n < kMaxSteps; t += 1000, n++) tick(utc - (simMs - t) / 1000, t);
  }
  tick(utc, simMs);
  return (int)g_fp.mode | (g_night ? 16 : 0) | (g_held ? 32 : 0) | (g_rot.face + 1) << 6;
}

int sim_turns() { return (int)g_turns; }        // face changes so far (rotation turned on counts one)
const char* sim_face_label() { return g_rot.face < 0 ? "" : kFaces[g_rot.face].label; }   // the face turned to, "" = the saved screen
int sim_backlight() { return g_bl; }            // settingsBacklight now

// The screen now: the flight view, or the face (user = 1: always the saved screen, the caller picks the face)
// with the preview strip over it in Preview.
const uint16_t* sim_draw(int user) {
  const Rect all = {0, 0, 240, 240};
  uiThemeFlipped(frame());   // the device does it once a second (normal.cpp): uiDay for the flight view and strip
  if (g_fp.mode == FlightMode::Flight) {
    flightRender(g_fp, g_ms, nullptr, all, g_px);
    flightBands(g_fp, all, g_px);
  } else {
    screenRender(user || g_rot.face < 0 ? g_user : g_face, frame(), all, g_px);
    if (g_fp.mode == FlightMode::Preview) flightBadge(g_fp, all, g_px);
  }
  return g_px;
}

const uint16_t* sim_render(uint32_t utc, int32_t tz, uint32_t simMs, int user) {
  sim_step(utc, tz, simMs);
  return sim_draw(user);
}
}
