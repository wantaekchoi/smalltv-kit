// staJoin on the ESP32 core (src/net/io/esp32/sta_join.h) against its station (test/support/device/ESP8266WiFi.h).
#include "../../src/net/io/esp32/sta_join.h"
#include <unity.h>

void setUp() { WiFi = FakeWiFi(); }
void tearDown() {}

static void not_joined_starts_a_join() { staJoin(); TEST_ASSERT_EQUAL_INT(1, WiFi.STA.joins); }

// The lease ran out: still joined, no address, so the status is no longer "connected". The retry must leave the network
// and join again; begin() alone does nothing there.
static void joined_without_an_address_joins_again() {
  WiFi.STA.joined = true;
  staJoin();
  TEST_ASSERT_EQUAL_INT_MESSAGE(1, WiFi.STA.joins, "the retry started no join");
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(not_joined_starts_a_join);
  RUN_TEST(joined_without_an_address_joins_again);
  return UNITY_END();
}
