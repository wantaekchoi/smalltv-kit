#include "sun.h"
#include "gen_kit.h"   // genSin

namespace {
int16_t g_lat10, g_lon10;   // the place, tenths of a degree; both 0 = none
const int16_t kTanQ12[15] PROGMEM = {0, 358, 722, 1097, 1491, 1910, 2365, 2868, 3437, 4096, 4881, 5850, 7094, 8784, 11254};   // tan 0, 5 .. 70 deg
const uint16_t kDays[12] PROGMEM = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};

int32_t tanQ12(int32_t deg10) {   // 0 .. 650
  int32_t i = deg10 / 50, f = deg10 % 50;
  int32_t a = (int16_t)pgm_read_word(kTanQ12 + i), b = (int16_t)pgm_read_word(kTanQ12 + i + 1);
  return a + (b - a) * f / 50;
}
}  // namespace

void sunPlace(int32_t latE6, int32_t lonE6) { g_lat10 = (int16_t)(latE6 / 100000); g_lon10 = (int16_t)(lonE6 / 100000); }

void sunTimes(const Frame& f, int16_t* rise, int16_t* set) {
  *rise = 360; *set = 1080;
  if (!g_lat10 && !g_lon10) return;
  uint8_t mon = f.mon >= 1 && f.mon <= 12 ? f.mon : 1;
  int32_t day = pgm_read_word(kDays + mon - 1) + f.mday;
  int32_t decl100 = -2344 * genSin((uint32_t)((day + 10) * 256 / 365 + 64)) / 127;   // solar declination, 1/100 deg
  int32_t r = decl100 * 183 / 256, tanD = r + r * (r * r / 3 / 4096) / 4096;        // tan, Q12 (rad + rad^3 / 3)
  int32_t lat = g_lat10 < 0 ? -g_lat10 : g_lat10;
  int32_t tanL = tanQ12(lat > 650 ? 650 : lat) * (g_lat10 < 0 ? -1 : 1);
  int32_t x = tanL * tanD / 4096;                                                    // cos of the sunset hour angle, negated
  x = x > 3900 ? 3900 : (x < -3900 ? -3900 : x);
  int32_t asinQ12 = x + x * x / 4096 * x / 4096 / 6;
  int32_t half = 360 + asinQ12 * 229 / 4096;   // half the day in minutes: (90 deg + asin x) * 4 min/deg
  // The zone, minutes east, modulo a day: from hh:mm vs nowUtc it is only known that way (UTC+13 and UTC-11 read
  // alike), and the solar noon it gives is right modulo a day too, as zone and longitude cancel. So noon is taken in
  // 0..1439; rise may come out below 0 or set past 1440 (sunUp compares modulo a day).
  int32_t zone = 0;
  if (f.nowUtc) zone = ((f.hh * 60 + f.mm) - (int32_t)(f.nowUtc / 60 % 1440) + 1440) % 1440;
  int32_t noon = ((720 + zone - g_lon10 * 4 / 10) % 1440 + 1440) % 1440;
  *rise = (int16_t)(noon - half); *set = (int16_t)(noon + half);
}

int32_t sunWrap(int32_t m, int32_t from) { return from + ((m - from) % 1440 + 1440) % 1440; }

bool sunUp(int32_t m, int16_t rise, int16_t set) { return sunWrap(m, rise) < set; }
