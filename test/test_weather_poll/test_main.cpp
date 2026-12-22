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
}
void tearDown() {}

// The place is changed while the old place's request is under way: that forecast is not shown as the new place's, and the
// new one is asked at once, not 15 minutes later.
static void a_place_changed_during_a_request_drops_its_answer() {
  fake::set.latE6 = 10000000; fake::set.lonE6 = 20000000;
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

int main() {
  UNITY_BEGIN();
  RUN_TEST(a_place_changed_during_a_request_drops_its_answer);
  return UNITY_END();
}
