#include <unity.h>
#include "poll_sched.h"

void setUp() {}
void tearDown() {}

static constexpr uint32_t kMin = 60000;

// R3: at night a 15 min wait is 60 min; judged at each check, so it lifts the moment night ends (a 05:50 poll
// is due 06:05, not 06:50).
static void r3_night_is_four_times_the_wait() {
  TEST_ASSERT_FALSE(pollDue(0, 15 * kMin, 59 * kMin, true, false, true));
  TEST_ASSERT_TRUE(pollDue(0, 15 * kMin, 60 * kMin, true, false, true));
  TEST_ASSERT_TRUE(pollDue(0, 15 * kMin, 15 * kMin, false, false, true));
  // 05:50 poll, 06:00 check (10 min gone): night says no, day says no until 06:05, then yes.
  TEST_ASSERT_FALSE(pollDue(0, 15 * kMin, 10 * kMin, false, false, true));
  TEST_ASSERT_TRUE(pollDue(0, 15 * kMin, 15 * kMin, false, false, true));
  // 05:30 poll, 06:00 check (30 min gone): night held it, day lets it go at once.
  TEST_ASSERT_FALSE(pollDue(0, 15 * kMin, 30 * kMin, true, false, true));
  TEST_ASSERT_TRUE(pollDue(0, 15 * kMin, 30 * kMin, false, false, true));
}

// R1: backlight 0 holds every poll, however overdue.
static void r1_backlight_off_holds() {
  TEST_ASSERT_FALSE(pollDue(0, 0, 1000 * kMin, false, true, true));
  TEST_ASSERT_TRUE(pollDue(0, 0, 1000 * kMin, false, false, true));
}

// R2: not on screen = skipped; seen again past its due = at once.
static void r2_unseen_skips_then_due_at_once() {
  TEST_ASSERT_FALSE(pollDue(0, 15 * kMin, 40 * kMin, false, false, false));
  TEST_ASSERT_TRUE(pollDue(0, 15 * kMin, 40 * kMin, false, false, true));
  TEST_ASSERT_FALSE(pollDue(0, 15 * kMin, 10 * kMin, false, false, true));   // seen but not due yet
}

// First poll at once (wait 0); every wait thereafter, also across the millis() wrap (was FlightPoll::due).
static void first_at_once_then_every_wait_across_wrap() {
  TEST_ASSERT_TRUE(pollDue(0, 0, 5000, false, false, true));
  TEST_ASSERT_FALSE(pollDue(5000, 180000, 5000 + 180000 - 1, false, false, true));
  TEST_ASSERT_TRUE(pollDue(5000, 180000, 5000 + 180000, false, false, true));
  uint32_t last = 0xFFFFFFFFu - 1000;
  TEST_ASSERT_FALSE(pollDue(last, 180000, 10000, false, false, true));
  TEST_ASSERT_TRUE(pollDue(last, 180000, 180000 - 1001, false, false, true));
}

// One request at a time: while one feature's poll is under way, a due one waits; it starts the loop after.
static void one_request_at_a_time() {
  PollSlot s[3] = {{0, 0}, {0, 0}, {0, 0}};
  uint8_t calls[3] = {0, 0, 0}, busy = kPollNone;
  auto slot = [&](uint8_t i) { return i == 2 ? nullptr : &s[i]; };   // feature 2 does not poll
  auto seen = [](uint8_t) { return true; };
  auto poll = [&](uint8_t i) -> uint32_t { calls[i]++; return i == 0 && calls[0] < 3 ? 0 : 1000; };
  pollTurn(3, busy, 10, false, false, slot, seen, poll);   // 0 starts, under way
  TEST_ASSERT_EQUAL_UINT8(0, busy);
  pollTurn(3, busy, 11, false, false, slot, seen, poll);   // 0 still under way; 1 waits
  TEST_ASSERT_EQUAL_UINT8(0, calls[1]);
  TEST_ASSERT_EQUAL_UINT32(1, pollSleepMs(3, busy, 11, false, false, slot, seen, 50));   // step it soon
  pollTurn(3, busy, 12, false, false, slot, seen, poll);   // 0 done: waits 1000 from when it started (10)
  TEST_ASSERT_EQUAL_UINT8(kPollNone, busy);
  TEST_ASSERT_EQUAL_UINT32(10, s[0].lastMs); TEST_ASSERT_EQUAL_UINT32(1000, s[0].waitMs);
  pollTurn(3, busy, 13, false, false, slot, seen, poll);   // now 1
  TEST_ASSERT_EQUAL_UINT8(1, calls[1]);
  TEST_ASSERT_EQUAL_UINT32(50, pollSleepMs(3, busy, 13, false, false, slot, seen, 50));
  TEST_ASSERT_EQUAL_UINT32(997, pollSleepMs(3, busy, 13, false, false, slot, seen, 5000));   // 0 is due at 1010
  TEST_ASSERT_EQUAL_UINT32(5000, pollSleepMs(3, busy, 13, false, true, slot, seen, 5000));   // held: nothing
  TEST_ASSERT_EQUAL_UINT8(0, calls[2]);
}

// A feature sets waitMs = 0 when what it polls for changed (a new place, a new area pack). Set while its request is under
// way, the answer that comes is for the old one: it is asked again at once, not after that answer's whole wait.
static void a_change_during_a_request_is_asked_at_once() {
  PollSlot s = {0, 0};
  uint8_t calls = 0, busy = kPollNone;
  auto slot = [&](uint8_t) { return &s; };
  auto seen = [](uint8_t) { return true; };
  auto poll = [&](uint8_t) -> uint32_t { return ++calls % 2 ? 0 : 15 * kMin; };   // two turns a request
  pollTurn(1, busy, 10, false, false, slot, seen, poll);
  TEST_ASSERT_EQUAL_UINT8(0, busy);
  s.waitMs = 0;                                             // the change
  pollTurn(1, busy, 11, false, false, slot, seen, poll);    // the old answer
  TEST_ASSERT_EQUAL_UINT8(kPollNone, busy);
  TEST_ASSERT_EQUAL_UINT32(0, pollSleepMs(1, busy, 12, true, false, slot, seen, 50));
  pollTurn(1, busy, 12, true, false, slot, seen, poll);
  TEST_ASSERT_EQUAL_UINT8_MESSAGE(3, calls, "asked again");
  pollTurn(1, busy, 13, false, false, slot, seen, poll);    // no change this time: its own wait
  TEST_ASSERT_EQUAL_UINT32(15 * kMin, s.waitMs);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(r3_night_is_four_times_the_wait);
  RUN_TEST(r1_backlight_off_holds);
  RUN_TEST(r2_unseen_skips_then_due_at_once);
  RUN_TEST(first_at_once_then_every_wait_across_wrap);
  RUN_TEST(one_request_at_a_time);
  RUN_TEST(a_change_during_a_request_is_asked_at_once);
  return UNITY_END();
}
