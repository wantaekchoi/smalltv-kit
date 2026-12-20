#include <unity.h>
#include <stdio.h>
#include "rain.h"

void setUp() {}
void tearDown() {}

// Every record of test/data/rain_vectors.csv (answers of tools/gen_rain_vectors.py, see the file head) must match.
void vectors_match() {
  FILE* fp = fopen("test/data/rain_vectors.csv", "r");   // pio test runs from the project root
  TEST_ASSERT_NOT_NULL_MESSAGE(fp, "test/data/rain_vectors.csv");
  char line[512];
  int records = 0;
  while (fgets(line, sizeof line, fp)) {
    if (line[0] == '#') continue;
    unsigned f[57];
    int k = 0, off = 0, used;
    while (k < 57 && sscanf(line + off, "%u%n", &f[k], &used) == 1) { off += used; k++; }
    TEST_ASSERT_EQUAL_INT_MESSAGE(57, k, line);
    uint8_t hp[12];
    for (int i = 0; i < 12; i++) hp[i] = (uint8_t)f[5 + i];
    RainView v;
    rainView(hp, (uint8_t)f[0], (uint8_t)f[1], f[2], f[3], (uint16_t)f[4], &v);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(f[17], v.n, line);
    for (int i = 0; i < 12; i++) {
      TEST_ASSERT_EQUAL_UINT8_MESSAGE(f[18 + i], v.pct[i], line);
      TEST_ASSERT_EQUAL_UINT8_MESSAGE(f[30 + i], v.hour[i], line);
      TEST_ASSERT_EQUAL_INT16_MESSAGE((int16_t)f[45 + i], i < v.n ? rainBarHeight(v.pct[i], 44) : 0, line);
    }
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(f[42], (uint8_t)v.msg, line);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(f[43], v.from, line);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(f[44], v.clear, line);
    records++;
  }
  fclose(fp);
  TEST_ASSERT_EQUAL_INT(2000, records);
}

static RainView view(const uint8_t* hp, uint16_t ageMin = 0, uint8_t hpN = 12, uint8_t hpHour = 9) {
  RainView v;
  rainView(hp, hpN, hpHour, 0, 0, ageMin, &v);
  return v;
}
static void isDry(const RainView& v, uint8_t clear) {
  TEST_ASSERT_EQUAL(RainMsg::Dry, v.msg);
  TEST_ASSERT_EQUAL_UINT8(clear, v.clear);
}
static void isFrom(const RainView& v, uint8_t hour) {
  TEST_ASSERT_EQUAL(RainMsg::From, v.msg);
  TEST_ASSERT_EQUAL_UINT8(hour, v.from);
}

static const uint8_t kZero[12] = {};

// The bug: it rained before dawn, so today's maximum was high, and the next 12 hours are all 0.
void past_rain_only_is_dry() { isDry(view(kZero), 12); }

void rain_at_window_end_is_from() {
  const uint8_t hp[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 50};
  isFrom(view(hp), 20);
}

void limit_49_is_dry() {
  const uint8_t hp[12] = {49, 49, 49, 49, 49, 49, 49, 49, 49, 49, 49, 49};
  isDry(view(hp), 12);
}

void limit_50_is_from() {
  const uint8_t hp[12] = {49, 49, 49, 50, 49, 49, 49, 49, 49, 49, 49, 49};
  isFrom(view(hp), 12);
}

void rain_now_is_from_this_hour() {
  const uint8_t hp[12] = {50, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  isFrom(view(hp), 9);
}

void from_wraps_past_midnight() {
  const uint8_t hp[12] = {10, 20, 30, 60, 0, 0, 0, 0, 0, 0, 0, 0};
  isFrom(view(hp, 0, 12, 22), 1);
}

// A fetch 3 h old leaves 9 bars, and the sentence may only claim those.
void old_forecast_counts_what_is_left() {
  RainView v = view(kZero, 180);
  TEST_ASSERT_EQUAL_UINT8(9, v.n);
  isDry(v, 9);
  isDry(view(kZero, 179), 10);
  isDry(view(kZero, 719), 1);
}

void rain_gone_from_window_does_not_count() {
  const uint8_t hp[12] = {90, 90, 90, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  isFrom(view(hp, 179), 11);
  isDry(view(hp, 180), 9);
}

// Bars from 09:00 local (hpHour 9); the clock is s seconds past that. ageMin is the fetch's age, unrelated.
static const uint32_t kBar0 = 1793516400u;
static RainView atClock(const uint8_t* hp, uint32_t s, uint16_t ageMin) {
  RainView v;
  rainView(hp, 12, 9, kBar0, kBar0 + s, ageMin, &v);
  return v;
}
static const uint8_t kHotFirst[12] = {60, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

// Fetched 09:59, shown 10:58: 59 minutes old, but 09:00's bar is over.
void clock_59_minutes_old_drops_the_past_hour() {
  RainView v = atClock(kZero, 3600 + 58 * 60, 59);
  TEST_ASSERT_EQUAL_UINT8(11, v.n);
  TEST_ASSERT_EQUAL_UINT8(10, v.hour[0]);
  isDry(v, 11);
  isDry(atClock(kHotFirst, 3600 + 58 * 60, 59), 11);   // no "9시부터 비" for an hour that is gone
}

// Fetched 09:50, shown 10:04: only 14 minutes old.
void clock_14_minutes_old_across_the_hour() {
  RainView v = atClock(kZero, 3600 + 4 * 60, 14);
  TEST_ASSERT_EQUAL_UINT8(11, v.n);
  TEST_ASSERT_EQUAL_UINT8(10, v.hour[0]);
  isDry(v, 11);
  isDry(atClock(kHotFirst, 3600 + 4 * 60, 14), 11);
}

void clock_hour_boundary() {
  isFrom(atClock(kHotFirst, 3599, 0), 9);
  isDry(atClock(kHotFirst, 3600, 0), 11);
}

void clock_wins_over_age() {
  isDry(atClock(kZero, 3 * 3600, 0), 9);
  isDry(atClock(kZero, 3 * 3600, 65535), 9);
  isDry(atClock(kZero, 0, 600), 12);
}

// No clock: the fetch's age is all there is.
void no_clock_falls_back_to_age() {
  RainView v;
  rainView(kZero, 12, 9, kBar0, 0, 180, &v);
  TEST_ASSERT_EQUAL_UINT8(9, v.n);
  isDry(v, 9);
}

void clock_before_first_bar_drops_nothing() {
  RainView v;
  rainView(kHotFirst, 12, 9, kBar0, kBar0 - 7200, 0, &v);
  TEST_ASSERT_EQUAL_UINT8(12, v.n);
  isFrom(v, 9);
}

void clock_12_hours_on_is_none() {
  TEST_ASSERT_EQUAL(RainMsg::Dry, atClock(kZero, 12 * 3600 - 1, 0).msg);
  TEST_ASSERT_EQUAL(RainMsg::None, atClock(kZero, 12 * 3600, 0).msg);
  TEST_ASSERT_EQUAL(RainMsg::None, atClock(kZero, 65537u * 3600u, 0).msg);   // does not wrap back into the window
}

// A half-hour zone: bars start at :30 UTC, and the hour is counted from the bar, not from the UTC hour.
void clock_counts_from_the_bar() {
  RainView v;
  rainView(kZero, 12, 9, kBar0 + 1800, kBar0 + 1800 + 3599, 0, &v);
  TEST_ASSERT_EQUAL_UINT8(12, v.n);
}

void front_null_is_none() {
  const uint8_t hp[12] = {kRainNone, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  RainView v = view(hp);
  TEST_ASSERT_EQUAL_UINT8(12, v.n);
  TEST_ASSERT_EQUAL(RainMsg::None, v.msg);
  TEST_ASSERT_EQUAL_UINT8(kRainNone, v.pct[0]);
  TEST_ASSERT_EQUAL_INT16(0, rainBarHeight(v.pct[0], 44));
}

// The dry claim stops at the gap; the hours after it are not promised.
void middle_null_stops_the_count() {
  const uint8_t hp[12] = {0, 0, 0, kRainNone, 0, 0, 0, 0, 0, 0, 0, 0};
  isDry(view(hp), 3);
  isDry(view(hp, 120), 1);       // the window now starts two bars later
  TEST_ASSERT_EQUAL(RainMsg::None, view(hp, 180).msg);   // and now on the null
  isDry(view(hp, 240), 8);       // and now past it
}

void rain_behind_a_null_is_from() {
  const uint8_t a[12] = {0, kRainNone, 60, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  isFrom(view(a), 11);
  const uint8_t b[12] = {kRainNone, 0, 60, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  isFrom(view(b), 11);
}

void no_bars_is_none() {
  TEST_ASSERT_EQUAL(RainMsg::None, view(kZero, 0, 0).msg);        // hpN 0
  TEST_ASSERT_EQUAL(RainMsg::None, view(kZero, 720).msg);         // 12 h old
  TEST_ASSERT_EQUAL(RainMsg::None, view(kZero, 0, 12, 24).msg);   // hour unknown
  RainView v = view(nullptr);
  TEST_ASSERT_EQUAL_UINT8(0, v.n);
  TEST_ASSERT_EQUAL(RainMsg::None, v.msg);
}

void unknown_age_drops_nothing() { isDry(view(kZero, 65535), 12); }

void hpn_past_the_array_is_clamped() { isDry(view(kZero, 0, 200), 12); }

// WMO 4677 codes open-meteo sends, one each side of every range, and codes it never sends.
void wmo_icon_table() {
  struct P { uint8_t code; WxIcon icon; };
  static const P k[] = {
    {0, WxIcon::Clear}, {1, WxIcon::Cloudy}, {2, WxIcon::Cloudy}, {3, WxIcon::Overcast}, {45, WxIcon::Fog},
    {48, WxIcon::Fog}, {51, WxIcon::Rain}, {57, WxIcon::Rain}, {61, WxIcon::Rain}, {65, WxIcon::Rain},
    {67, WxIcon::Rain}, {71, WxIcon::Snow}, {75, WxIcon::Snow}, {77, WxIcon::Snow}, {80, WxIcon::Shower},
    {82, WxIcon::Shower}, {85, WxIcon::Snow}, {86, WxIcon::Snow}, {95, WxIcon::Thunder}, {96, WxIcon::Thunder},
    {99, WxIcon::Thunder}, {4, WxIcon::None}, {44, WxIcon::None}, {46, WxIcon::None}, {50, WxIcon::None},
    {68, WxIcon::None}, {70, WxIcon::None}, {78, WxIcon::None}, {79, WxIcon::None}, {83, WxIcon::None},
    {84, WxIcon::None}, {87, WxIcon::None}, {94, WxIcon::None}, {100, WxIcon::None}, {255, WxIcon::None},
  };
  for (const P& p : k) {
    char m[8]; snprintf(m, sizeof m, "%u", p.code);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE((uint8_t)p.icon, (uint8_t)wmoIcon(p.code), m);
  }
}

// fromAt points into hp, past the hours already over.
void from_at_indexes_hp() {
  static const uint8_t hp[12] = {0, 0, 10, 20, 30, 40, 60, 80, 90, 70, 50, 30};
  RainView v;
  rainView(hp, 12, 9, kBar0, 0, 0, &v);
  TEST_ASSERT_EQUAL_UINT8(6, v.fromAt);
  rainView(hp, 12, 9, kBar0, kBar0 + 2 * 3600, 0, &v);   // two bars gone
  TEST_ASSERT_EQUAL_UINT8(6, v.fromAt);
  TEST_ASSERT_EQUAL_UINT8(15, v.from);
  rainView(hp, 12, 9, kBar0, kBar0 + 7 * 3600, 0, &v);   // hour 15 over: 16 is next
  TEST_ASSERT_EQUAL_UINT8(7, v.fromAt);
  static const uint8_t dry[12] = {};
  rainView(dry, 12, 9, kBar0, 0, 0, &v);
  TEST_ASSERT_EQUAL_UINT8(0, v.fromAt);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(vectors_match);
  RUN_TEST(wmo_icon_table);
  RUN_TEST(from_at_indexes_hp);
  RUN_TEST(past_rain_only_is_dry);
  RUN_TEST(rain_at_window_end_is_from);
  RUN_TEST(limit_49_is_dry);
  RUN_TEST(limit_50_is_from);
  RUN_TEST(rain_now_is_from_this_hour);
  RUN_TEST(from_wraps_past_midnight);
  RUN_TEST(old_forecast_counts_what_is_left);
  RUN_TEST(rain_gone_from_window_does_not_count);
  RUN_TEST(clock_59_minutes_old_drops_the_past_hour);
  RUN_TEST(clock_14_minutes_old_across_the_hour);
  RUN_TEST(clock_hour_boundary);
  RUN_TEST(clock_wins_over_age);
  RUN_TEST(no_clock_falls_back_to_age);
  RUN_TEST(clock_before_first_bar_drops_nothing);
  RUN_TEST(clock_12_hours_on_is_none);
  RUN_TEST(clock_counts_from_the_bar);
  RUN_TEST(front_null_is_none);
  RUN_TEST(middle_null_stops_the_count);
  RUN_TEST(rain_behind_a_null_is_from);
  RUN_TEST(no_bars_is_none);
  RUN_TEST(unknown_age_drops_nothing);
  RUN_TEST(hpn_past_the_array_is_clamped);
  return UNITY_END();
}
