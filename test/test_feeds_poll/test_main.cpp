// The feeds feature's poll: features/feeds/feature.cpp, the real file.
#include "../../features/feeds/feature.cpp"
#include <unity.h>
#include "feature_poll.h"

void setUp() {}
void tearDown() {}

// A screen saved while the old screen's request is under way: its first source is asked at once, not a round (a minute)
// later.
static void a_screen_saved_during_a_request_is_asked_at_once() {
  strcpy(fake::body, "k=big\nt=1\n");
  strcpy(fake::screen.src[0], "old");
  turn(feature_feeds);
  TEST_ASSERT_NOT_NULL(strstr(fake::path, "GET /d/old?k=t "));
  strcpy(fake::screen.src[0], "new");
  strcpy(fake::screen.src[1], "two");
  turn(feature_feeds);
  fake::answered = true;
  turn(feature_feeds);
  turn(feature_feeds);
  TEST_ASSERT_NOT_NULL(strstr(fake::path, "GET /d/new?k=t "));
  fake::answered = true;
  for (int i = 0; i < 400; i++) turn(feature_feeds);
  TEST_ASSERT_NOT_NULL(strstr(fake::path, "GET /d/two?k=t "));   // then the rest of the round
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(a_screen_saved_during_a_request_is_asked_at_once);
  return UNITY_END();
}
