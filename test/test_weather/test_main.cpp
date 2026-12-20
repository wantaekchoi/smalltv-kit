#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "rain.h"
#include "weather_parse.h"


// test/data/open-meteo-sample.json: a real response (location fields replaced by 0 / "GMT"; the daily
// temperature_2m_max/min values were added by hand, precipitation_probability_max taken out).
static char g_sample[1024];
static uint32_t g_n;

static void loadSample() {
  FILE* fp = fopen("test/data/open-meteo-sample.json", "rb");   // pio test runs from the project root
  TEST_ASSERT_NOT_NULL_MESSAGE(fp, "test/data/open-meteo-sample.json");
  g_n = (uint32_t)fread(g_sample, 1, sizeof g_sample - 1, fp);
  fclose(fp);
  g_sample[g_n] = 0;
}

void setUp() { loadSample(); }
void tearDown() {}

// The sample with the first `from` replaced by `to`, into buf.
static uint32_t edited(char* buf, size_t cap, const char* from, const char* to) {
  const char* at = strstr(g_sample, from);
  TEST_ASSERT_NOT_NULL_MESSAGE(at, from);
  int n = snprintf(buf, cap, "%.*s%s%s", (int)(at - g_sample), g_sample, to, at + strlen(from));
  TEST_ASSERT_TRUE(n > 0 && (size_t)n < cap);
  return (uint32_t)n;
}

static WxErr parseEdited(const char* from, const char* to, Weather* w, uint32_t* t0) {
  static char buf[2200];
  uint32_t n = edited(buf, sizeof buf, from, to);
  return weatherParse(buf, n, w, t0);
}

static const uint8_t kHp[12] = {50, 30, 18, 19, 27, 31, 23, 11, 2, 0, 0, 0};
static const char kProbs[] = "[50,30,18,19,27,31,23,11,2,0,0,0]";

void weather_parse_sample_ok() {
  Weather w{};
  uint32_t t0 = 0;
  TEST_ASSERT_EQUAL(WxErr::Ok, weatherParse(g_sample, g_n, &w, &t0));
  TEST_ASSERT_TRUE(w.ok);
  TEST_ASSERT_EQUAL_UINT8(12, w.hpN);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(kHp, w.hp, 12);
  TEST_ASSERT_EQUAL_INT16(99, w.tempC10);
  TEST_ASSERT_EQUAL_INT16(123, w.tmaxC10);
  TEST_ASSERT_EQUAL_INT16(41, w.tminC10);
  TEST_ASSERT_EQUAL_UINT32(1793516400u, t0);
  TEST_ASSERT_EQUAL_UINT16(0, w.ageMin);
}

void weather_parse_null_slot() {
  Weather w{};
  uint32_t t0 = 0;
  TEST_ASSERT_EQUAL(WxErr::Ok, parseEdited(kProbs, "[50,null,18,19,27,31,23,11,2,0,0,0]", &w, &t0));
  TEST_ASSERT_EQUAL_UINT8(kRainNone, w.hp[1]);
  TEST_ASSERT_EQUAL_UINT8(50, w.hp[0]);
  TEST_ASSERT_EQUAL_UINT8(18, w.hp[2]);
}

// Today's high or low missing, null or empty: that value is kTempNone and the rest still counts.
void weather_parse_no_max_min() {
  const char* to[][2] = {{"[12.3]", "[null]"}, {"[4.1]", "[null]"}, {"[4.1]", "[]"},
                         {"\"temperature_2m_max\":[", "\"tmax\":["}, {",\"temperature_2m_min\":[4.1]", ""}};
  for (auto& e : to) {
    Weather w{};
    uint32_t t0 = 0;
    TEST_ASSERT_EQUAL_MESSAGE(WxErr::Ok, parseEdited(e[0], e[1], &w, &t0), e[1]);
    TEST_ASSERT_TRUE(w.ok);
    TEST_ASSERT_EQUAL_INT16(99, w.tempC10);
    TEST_ASSERT_EQUAL_UINT8(12, w.hpN);
    bool maxGone = strstr(e[0], "12.3") || strstr(e[0], "max");
    TEST_ASSERT_EQUAL_INT16(maxGone ? kTempNone : 123, w.tmaxC10);
    TEST_ASSERT_EQUAL_INT16(maxGone ? 41 : kTempNone, w.tminC10);
  }
}

// No daily key at all: the high and low are gone, the forecast still counts.
void weather_parse_no_daily() {
  Weather w{};
  uint32_t t0 = 0;
  TEST_ASSERT_EQUAL(WxErr::Ok, parseEdited("\"daily\":", "\"dayly\":", &w, &t0));
  TEST_ASSERT_TRUE(w.ok);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(kHp, w.hp, 12);
  TEST_ASSERT_EQUAL_INT16(kTempNone, w.tmaxC10);
  TEST_ASSERT_EQUAL_INT16(kTempNone, w.tminC10);
}

// A daily that is there but is not an object is a broken answer, not an absent one.
void weather_parse_daily_not_object() {
  static const char kDaily[] = "\"daily\":{\"time\":[1793458800],\"temperature_2m_max\":[12.3],\"temperature_2m_min\":[4.1]}";
  const char* to[] = {"\"daily\":null", "\"daily\":[]", "\"daily\":[1]", "\"daily\":1", "\"daily\":\"x\""};
  for (const char* e : to) {
    Weather w{};
    uint32_t t0 = 0;
    TEST_ASSERT_EQUAL_MESSAGE(WxErr::Missing, parseEdited(kDaily, e, &w, &t0), e);
    TEST_ASSERT_FALSE(w.ok);
  }
}

void weather_parse_length_mismatch() {
  Weather w{};
  uint32_t t0 = 0;
  TEST_ASSERT_EQUAL(WxErr::Length, parseEdited(kProbs, "[30,18,19,27,31,23,11,2,0,0,0]", &w, &t0));
  TEST_ASSERT_EQUAL(WxErr::Length, parseEdited(kProbs, "[50,30,18,19,27,31,23,11,2,0,0,0,0]", &w, &t0));
}

void weather_parse_missing() {
  Weather w{};
  uint32_t t0 = 0;
  TEST_ASSERT_EQUAL(WxErr::Missing, parseEdited("\"temperature_2m\":9.9", "\"temperature_2m\":null", &w, &t0));
  TEST_ASSERT_EQUAL(WxErr::Missing, parseEdited("\"precipitation_probability\":[", "\"precip\":[", &w, &t0));
  TEST_ASSERT_EQUAL(WxErr::Missing, parseEdited(kProbs, "{}", &w, &t0));   // not an array
}

void weather_parse_range() {
  Weather w{};
  uint32_t t0 = 0;
  TEST_ASSERT_EQUAL(WxErr::Range, parseEdited("[50,", "[101,", &w, &t0));
  TEST_ASSERT_EQUAL(WxErr::Range, parseEdited("[50,", "[-1,", &w, &t0));
  TEST_ASSERT_EQUAL(WxErr::Range, parseEdited("[50,", "[50.5,", &w, &t0));
  TEST_ASSERT_EQUAL(WxErr::Range, parseEdited("[50,", "[\"50\",", &w, &t0));
  TEST_ASSERT_EQUAL(WxErr::Range, parseEdited("9.9", "1e3", &w, &t0));
  TEST_ASSERT_EQUAL(WxErr::Range, parseEdited("9.9", "100.0", &w, &t0));   // |t| < 100, like max and min
  TEST_ASSERT_EQUAL(WxErr::Range, parseEdited("[12.3]", "[100.0]", &w, &t0));
  TEST_ASSERT_EQUAL(WxErr::Range, parseEdited("[4.1]", "[-100.0]", &w, &t0));
  TEST_ASSERT_EQUAL(WxErr::Range, parseEdited("[4.1]", "[\"4\"]", &w, &t0));
  TEST_ASSERT_EQUAL(WxErr::Ok, parseEdited("[4.1]", "[-99.9]", &w, &t0));
  TEST_ASSERT_EQUAL_INT16(-999, w.tminC10);
  TEST_ASSERT_EQUAL(WxErr::Range, parseEdited("1793520000", "1793520001", &w, &t0));   // not an hour later
  TEST_ASSERT_EQUAL(WxErr::Ok, parseEdited("9.9", "-12.35", &w, &t0));
  TEST_ASSERT_EQUAL_INT16(-124, w.tempC10);   // half away from zero
  TEST_ASSERT_EQUAL(WxErr::Ok, parseEdited("[50,", "[100.0,", &w, &t0));
  TEST_ASSERT_EQUAL_UINT8(100, w.hp[0]);
}

void weather_parse_too_big() {
  static char buf[kWxMax + 2];
  memset(buf, ' ', sizeof buf);
  memcpy(buf, g_sample, g_n);
  Weather w{};
  uint32_t t0 = 0;
  TEST_ASSERT_EQUAL(WxErr::Ok, weatherParse(buf, kWxMax, &w, &t0));   // trailing blanks up to the cap
  TEST_ASSERT_EQUAL(WxErr::TooBig, weatherParse(buf, kWxMax + 1, &w, &t0));
}

void weather_parse_truncated() {
  Weather w{};
  uint32_t t0 = 0;
  const uint32_t cut[] = {g_n - 1, g_n / 2, 1u, 0u};
  for (uint32_t n : cut) TEST_ASSERT_EQUAL(WxErr::Syntax, weatherParse(g_sample, n, &w, &t0));
  TEST_ASSERT_EQUAL(WxErr::Syntax, parseEdited("[50,30,", "[50,,30,", &w, &t0));
  TEST_ASSERT_EQUAL(WxErr::Syntax, parseEdited("}}", "}} x", &w, &t0));
}

void weather_parse_failure_keeps_out() {
  Weather w, ref;
  memset(&w, 0xA5, sizeof w);
  memcpy(&ref, &w, sizeof w);
  uint32_t t0 = 7;
  const char* to[][2] = {{"[50,", "[101,"}, {"2,0,0,0]", "2,0,0,101]"}, {kProbs, "[1]"}, {"\"hourly\":", "\"h\":"}, {"[50,30,", "[50,,30,"}, {"[12.3]", "[100.0]"}};
  for (auto& e : to) {
    TEST_ASSERT_NOT_EQUAL(WxErr::Ok, parseEdited(e[0], e[1], &w, &t0));
    TEST_ASSERT_EQUAL_MEMORY(&ref, &w, sizeof w);
    TEST_ASSERT_EQUAL_UINT32(7, t0);
  }
  TEST_ASSERT_EQUAL(WxErr::Syntax, weatherParse(g_sample, g_n - 1, &w, &t0));
  TEST_ASSERT_EQUAL_MEMORY(&ref, &w, sizeof w);
}

// What weather.cpp does with time[0]: localtime in the device's zone gives hpHour, so the labels
// (every third bar) follow the device's zone, across midnight too.
// test/data/open-meteo-forecast.json: a real 6-day answer (location fields replaced by 0 / "Etc/GMT-9").
static uint32_t loadForecast(char* buf, size_t cap) {
  FILE* fp = fopen("test/data/open-meteo-forecast.json", "rb");
  TEST_ASSERT_NOT_NULL(fp);
  uint32_t n = (uint32_t)fread(buf, 1, cap, fp);
  fclose(fp);
  TEST_ASSERT_TRUE(n < cap);
  return n;
}

void weather_parse_forecast_days() {
  static char b[kWxMax + 1];
  uint32_t n = loadForecast(b, sizeof b);
  Weather w{};
  uint32_t t0 = 0;
  TEST_ASSERT_EQUAL(WxErr::Ok, weatherParse(b, n, &w, &t0));
  static const uint8_t hc[12] = {1, 1, 0, 1, 1, 1, 1, 2, 2, 2, 2, 2};
  TEST_ASSERT_EQUAL_UINT8_ARRAY(hc, w.hc, 12);
  TEST_ASSERT_EQUAL_UINT8(6, w.dN);
  TEST_ASSERT_EQUAL_UINT32(1794754800u, w.day0Utc);
  static const uint8_t code[6] = {2, 61, 53, 51, 51, 1};
  static const int8_t hi[6] = {16, 13, 12, 7, 5, 4}, lo[6] = {6, 9, 5, 1, -2, -4};   // 15.9 13.2 11.5 ..., -1.8 -4.1
  TEST_ASSERT_EQUAL_UINT8_ARRAY(code, w.dCode, 6);
  TEST_ASSERT_EQUAL_INT8_ARRAY(hi, w.dMax, 6);
  TEST_ASSERT_EQUAL_INT8_ARRAY(lo, w.dMin, 6);
  TEST_ASSERT_EQUAL_INT16(159, w.tmaxC10);   // today's from the same arrays
}

// Edited copies of the forecast sample: what is optional, what fails.
static WxErr parseForecastEdited(const char* from, const char* to, Weather* w) {
  static char b[kWxMax + 1], e[kWxMax + 64];
  uint32_t n = loadForecast(b, sizeof b);
  b[n] = 0;
  const char* at = strstr(b, from);
  TEST_ASSERT_NOT_NULL_MESSAGE(at, from);
  int m = snprintf(e, sizeof e, "%.*s%s%s", (int)(at - b), b, to, at + strlen(from));
  uint32_t t0 = 0;
  return weatherParse(e, (uint32_t)m, w, &t0);
}

void weather_parse_forecast_edges() {
  Weather w{};
  // More than kWxDays days: the first six kept. daily.time and daily.weather_code must agree.
  TEST_ASSERT_EQUAL(WxErr::Ok, parseForecastEdited("1795186800],\"weather_code\":[2,61,53,51,51,1]",
                                                   "1795186800,1795273200],\"weather_code\":[2,61,53,51,51,1,0]", &w));
  TEST_ASSERT_EQUAL_UINT8(6, w.dN);
  TEST_ASSERT_EQUAL_UINT8(1, w.dCode[5]);
  TEST_ASSERT_EQUAL(WxErr::Length, parseForecastEdited("1795186800]", "1795186800,1795273200]", &w));
  // Null day code and temperatures: that slot only.
  TEST_ASSERT_EQUAL(WxErr::Ok, parseForecastEdited("[2,61,53,51,51,1]", "[2,null,53,51,51,1]", &w));
  TEST_ASSERT_EQUAL_UINT8(kWmoNone, w.dCode[1]);
  TEST_ASSERT_EQUAL_UINT8(53, w.dCode[2]);
  TEST_ASSERT_EQUAL(WxErr::Ok, parseForecastEdited("[6.1,8.7,", "[6.1,null,", &w));
  TEST_ASSERT_EQUAL_INT8(kDegNone, w.dMin[1]);
  TEST_ASSERT_EQUAL(WxErr::Ok, parseForecastEdited("[15.9,13.2,11.5,7.1,5.1,4.0]", "[15.9,13.2,11.5]", &w));
  TEST_ASSERT_EQUAL_INT8(12, w.dMax[2]);
  TEST_ASSERT_EQUAL_INT8(kDegNone, w.dMax[3]);
  // No daily weather_code: no days, still a forecast.
  TEST_ASSERT_EQUAL(WxErr::Ok, parseForecastEdited("\"weather_code\":[2,61,53,51,51,1],", "", &w));
  TEST_ASSERT_EQUAL_UINT8(0, w.dN);
  // No hourly weather_code: every hour none.
  TEST_ASSERT_EQUAL(WxErr::Ok, parseForecastEdited(",\"weather_code\":[1,1,0,1,1,1,1,2,2,2,2,2]", "", &w));
  TEST_ASSERT_EQUAL_UINT8(kWmoNone, w.hc[0]);
  TEST_ASSERT_EQUAL_UINT8(6, w.dN);
  // Failures.
  TEST_ASSERT_EQUAL(WxErr::Length, parseForecastEdited("[1,1,0,1,1,1,1,2,2,2,2,2]", "[1,1,0,1,1,1,1,2,2,2,2]", &w));
  TEST_ASSERT_EQUAL(WxErr::Range, parseForecastEdited("[1,1,0,1,1,1,1,2,2,2,2,2]", "[1,1,0,1,1,1,1,2,2,2,2,100]", &w));
  TEST_ASSERT_EQUAL(WxErr::Range, parseForecastEdited("[2,61,53,51,51,1]", "[2,61,53,51,51,1.5]", &w));
  TEST_ASSERT_EQUAL(WxErr::Range, parseForecastEdited("[2,61,53,51,51,1]", "[2,61,53,51,51,-1]", &w));
  TEST_ASSERT_EQUAL(WxErr::Range, parseForecastEdited("[6.1,8.7,4.5,1.4,-1.8,-4.1]", "[6.1,8.7,4.5,1.4,-1.8,-104.1]", &w));
  TEST_ASSERT_EQUAL(WxErr::Range, parseForecastEdited("\"time\":[1794754800", "\"time\":[-1", &w));
}

static void labels(const char* tz, uint32_t t0, const uint8_t want[4]) {
  setenv("TZ", tz, 1);
  tzset();
  time_t t = (time_t)t0;
  struct tm tm;
  localtime_r(&t, &tm);
  uint8_t hp[12] = {};
  RainView v;
  rainView(hp, 12, (uint8_t)tm.tm_hour, 0, 0, 0, &v);
  uint8_t got[4] = {v.hour[0], v.hour[3], v.hour[6], v.hour[9]};
  TEST_ASSERT_EQUAL_UINT8_ARRAY(want, got, 4);
}

void weather_hours_local() {
  // The sample's time[0] is 07:00 UTC; 7 hours later is 14:00 UTC = 23:00 KST.
  static char buf[2200];
  char times[200];
  uint32_t first = 1793516400u + 7 * 3600;
  int n = snprintf(times, sizeof times, "[%u", first);
  for (int k = 1; k < 12; k++) n += snprintf(times + n, sizeof times - n, ",%u", first + 3600u * k);
  snprintf(times + n, sizeof times - n, "]");
  uint32_t len = edited(buf, sizeof buf,
                        "[1793516400,1793520000,1793523600,1793527200,1793530800,1793534400,1793538000,"
                        "1793541600,1793545200,1793548800,1793552400,1793556000]", times);
  Weather w{};
  uint32_t t0 = 0;
  TEST_ASSERT_EQUAL(WxErr::Ok, weatherParse(buf, len, &w, &t0));
  TEST_ASSERT_EQUAL_UINT32(first, t0);
  const uint8_t kst[4] = {23, 2, 5, 8}, utc[4] = {14, 17, 20, 23};
  labels("KST-9", t0, kst);
  labels("UTC0", t0, utc);
}

// ADR-0010 2.9: the request carries the place rounded to 0.01 degree; the exact setting is not in it. Made-up places.
static void lonlat(char* out, uint32_t cap, int32_t lat, int32_t lon) { TEST_ASSERT_TRUE(wxRequestPath(out, cap, lat, lon) > 0); }
static void assertPlace(int32_t lat, int32_t lon, const char* want) {
  char p[300];
  lonlat(p, sizeof p, lat, lon);
  TEST_ASSERT_EQUAL_STRING_LEN("/v1/forecast?latitude=", p, 22);
  TEST_ASSERT_EQUAL_UINT32(strlen(p), wxRequestPath(p, sizeof p, lat, lon));
  TEST_ASSERT_NOT_NULL_MESSAGE(strstr(p, want), p);
  TEST_ASSERT_NOT_NULL(strstr(p, "&current=temperature_2m&hourly=precipitation_probability,weather_code"));
  TEST_ASSERT_NOT_NULL(strstr(p, "&timezone=auto&timeformat=unixtime"));
}
void weather_request_rounds_to_hundredth() {
  assertPlace(10123456, 20654321, "latitude=10.12&longitude=20.65&");
  assertPlace(10125000, 20005000, "latitude=10.13&longitude=20.01&");     // a half rounds away from zero
  assertPlace(10004999, 20004999, "latitude=10.00&longitude=20.00&");
  assertPlace(-10125000, -20125000, "latitude=-10.13&longitude=-20.13&");
  assertPlace(-4000, -4999, "latitude=0.00&longitude=0.00&");              // no "-0.00"
  assertPlace(-5000, 5000, "latitude=-0.01&longitude=0.01&");
  assertPlace(0, 0, "latitude=0.00&longitude=0.00&");
  assertPlace(89999999, 179999999, "latitude=90.00&longitude=180.00&");
  assertPlace(-90000000, -180000000, "latitude=-90.00&longitude=-180.00&");
  assertPlace(9990000, 999000, "latitude=9.99&longitude=1.00&");
  // 0.004 degree apart in the same cell: the same request, so the second place is not told to the upstream
  char a[300], b[300];
  lonlat(a, sizeof a, 10121000, 20121000);
  lonlat(b, sizeof b, 10124999, 20118000);
  TEST_ASSERT_EQUAL_STRING(a, b);
  // no digit past the second decimal of either coordinate, and none of the exact digits
  lonlat(a, sizeof a, 10123456, 20654321);
  TEST_ASSERT_NULL(strstr(a, "10.123"));
  TEST_ASSERT_NULL(strstr(a, "20.654"));
  TEST_ASSERT_NULL(strstr(a, "3456"));
}
void weather_request_cap() {
  char p[300];
  uint32_t n = wxRequestPath(p, sizeof p, 10123456, 20654321);
  char q[300];
  TEST_ASSERT_EQUAL_UINT32(n, wxRequestPath(q, n + 1, 10123456, 20654321));   // exactly fits
  TEST_ASSERT_EQUAL_UINT32(0, wxRequestPath(q, n, 10123456, 20654321));       // one short: nothing, and a NUL
  TEST_ASSERT_EQUAL_UINT8(0, (uint8_t)q[0]);
  TEST_ASSERT_EQUAL_UINT32(0, wxRequestPath(q, 0, 0, 0));
  TEST_ASSERT_TRUE(n < 248);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(weather_parse_sample_ok);
  RUN_TEST(weather_parse_null_slot);
  RUN_TEST(weather_parse_no_max_min);
  RUN_TEST(weather_parse_no_daily);
  RUN_TEST(weather_parse_daily_not_object);
  RUN_TEST(weather_parse_length_mismatch);
  RUN_TEST(weather_parse_missing);
  RUN_TEST(weather_parse_range);
  RUN_TEST(weather_parse_too_big);
  RUN_TEST(weather_parse_truncated);
  RUN_TEST(weather_parse_failure_keeps_out);
  RUN_TEST(weather_parse_forecast_days);
  RUN_TEST(weather_parse_forecast_edges);
  RUN_TEST(weather_hours_local);
  RUN_TEST(weather_request_rounds_to_hundredth);
  RUN_TEST(weather_request_cap);
  return UNITY_END();
}
