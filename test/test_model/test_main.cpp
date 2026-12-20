#include <unity.h>
#include "geo.h"
#include "transit.h"

void setUp() {}
void tearDown() {}

// The contract's limits fit the model's fields (contract_limits.h is made from the schemas).
static void limits_fit_the_fields() {
  TEST_ASSERT_TRUE(kRouteMax <= 0xFF && kStopMax <= 0xFF && kBoardMax <= 0xFF);
  TEST_ASSERT_TRUE(kLabelMax + kTextSlots <= 0xFF && kLabelMax <= kLabelText);
  TEST_ASSERT_TRUE(kPtMax < 0xFFFF);
  TEST_ASSERT_TRUE(kNextMinS < kNextDefaultS && kNextDefaultS < kNextMaxS);
  TEST_ASSERT_EQUAL(5, kModeAir);   // after GTFS route_type 0..4
}

// A departure counts down by itself: due + delay - time since it came - its age.
static void departure_counts_down() {
  Departure d = {0, 1, 0, kFlagLive, 120, 60, };
  TEST_ASSERT_EQUAL_INT32(180, departureLeftS(d, 0, 0));
  TEST_ASSERT_EQUAL_INT32(170, departureLeftS(d, 10999, 0));
  TEST_ASSERT_EQUAL_INT32(160, departureLeftS(d, 10000, 10));
  TEST_ASSERT_EQUAL_INT32(-20, departureLeftS(d, 200000, 0));
}

static void vehicle_union_holds_either_kind() {
  Vehicle v = {};
  v.kind = kOnLine; v.line.a = 3; v.line.b = 4; v.line.p = 200; v.line.s = 65535;
  TEST_ASSERT_EQUAL_UINT16(65535, v.line.s);
  v.kind = kFree; v.free.eDam = -3400; v.free.nDam = 1200; v.free.trk = -1; v.free.altHft = 450;
  TEST_ASSERT_EQUAL_INT16(-3400, v.free.eDam);
  TEST_ASSERT_EQUAL_INT16(-1, v.free.trk);
}

// Flat-earth metres: 0.01 deg of latitude is 1,112 m; of longitude at 60 deg (cos 0.5) 556 m.
static void geo_metres() {
  TEST_ASSERT_EQUAL_INT32(1112, geoNorthM(37010000, 37000000));
  TEST_ASSERT_EQUAL_INT32(-1112, geoNorthM(36990000, 37000000));
  TEST_ASSERT_EQUAL_INT32(556, geoEastM(10010000, 10000000, 8192));
  TEST_ASSERT_EQUAL_INT32(-556, geoEastM(9990000, 10000000, 8192));
  TEST_ASSERT_TRUE(geoDist2(30000, 40000) == 2500000000LL);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(limits_fit_the_fields);
  RUN_TEST(departure_counts_down);
  RUN_TEST(vehicle_union_holds_either_kind);
  RUN_TEST(geo_metres);
  return UNITY_END();
}
