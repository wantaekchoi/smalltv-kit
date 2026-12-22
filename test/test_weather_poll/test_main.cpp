// The weather feature's poll: features/weather/feature.cpp, the real file.
#include "../../features/weather/feature.cpp"
#include <unity.h>
#include "feature_poll.h"

static bool shows() { Frame f{}; feature_weather.frame(f); return frameWx(f).ok; }

void setUp() {
  FILE* fp = fopen("test/data/open-meteo-sample.json", "rb");
  TEST_ASSERT_NOT_NULL(fp);
  fake::body[fread(fake::body, 1, sizeof fake::body - 1, fp)] = 0;
  fclose(fp);
  fake::dns = 1; fake::up = true; fake::asks = 0;
}
void tearDown() {}

// The first request after boot does not connect: it is a failure like any other, shown and tried again in 2 minutes. (The
// place read from the settings at boot is no change during a request.) First: it needs the state at boot.
static void a_failed_connect_at_boot_is_tried_again_soon() {
  fake::set.latE6 = 10500000; fake::set.lonE6 = 20000000;
  fake::up = false;
  turn(feature_weather);
  const char* why = "";
  TEST_ASSERT_EQUAL_INT(1, fake::asks);
  TEST_ASSERT_EQUAL_UINT32(120000, feature_weather.slot->waitMs);
  TEST_ASSERT_EQUAL_UINT8(kStatusWarning, feature_weather.status(&why));
  TEST_ASSERT_EQUAL_STRING("net", why);
}

// The place is changed while the old place's request is under way: that forecast is not shown as the new place's, and the
// new one is asked at once, not 15 minutes later.
static void a_place_changed_during_a_request_drops_its_answer() {
  fake::set.latE6 = 10000000;
  turn(feature_weather);
  TEST_ASSERT_EQUAL_INT(1, fake::asks);
  TEST_ASSERT_NOT_NULL(strstr(fake::path, "=10.00"));
  fake::set.latE6 = 9000000;    // POST /api/settings
  turn(feature_weather);
  fake::answered = true;
  turn(feature_weather);
  TEST_ASSERT_FALSE_MESSAGE(shows(), "the old place's forecast on the new place's screen");
  turn(feature_weather);
  TEST_ASSERT_EQUAL_INT_MESSAGE(2, fake::asks, "the new place asked at once");
  TEST_ASSERT_NOT_NULL(strstr(fake::path, "=9.00"));
  fake::answered = true;
  turn(feature_weather);
  TEST_ASSERT_TRUE(shows());
  for (int i = 0; i < 100; i++) turn(feature_weather);
  TEST_ASSERT_EQUAL_INT(2, fake::asks);   // then every 15 minutes
}

// Changed before the request goes out (DNS still waiting): the request asks for the new place, and its answer is shown.
// When that request fails instead, the new place is asked at once.
static void a_place_changed_before_the_request_goes_out_is_the_one_asked() {
  fake::set.latE6 = 10000000;
  fake::dns = 0;
  turn(feature_weather);
  fake::set.latE6 = 9000000;
  turn(feature_weather);
  fake::dns = -1;
  turn(feature_weather);
  fake::dns = 0;
  turn(feature_weather);
  TEST_ASSERT_EQUAL_INT(2, fake::asks);
  fake::set.latE6 = 10000000;
  turn(feature_weather);
  fake::dns = 1;
  turn(feature_weather);
  TEST_ASSERT_NOT_NULL(strstr(fake::path, "=10.00"));
  fake::answered = true;
  turn(feature_weather);
  TEST_ASSERT_TRUE(shows());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(a_failed_connect_at_boot_is_tried_again_soon);
  RUN_TEST(a_place_changed_during_a_request_drops_its_answer);
  RUN_TEST(a_place_changed_before_the_request_goes_out_is_the_one_asked);
  return UNITY_END();
}
