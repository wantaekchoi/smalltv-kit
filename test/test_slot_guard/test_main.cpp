#include <unity.h>
#include <string.h>
#include "slot_guard.h"

void setUp() {}
void tearDown() {}

// The device as the bootloader sees it: otadata names one slot, a reset boots it. Slot 0 holds the image this one
// replaced (the seller's or our previous one), 1 the running one.
struct Device : SlotPort {
  int otadata = 1;            // the updater (ours or the seller's) pointed it at the new image
  bool otherValid = true;     // the other slot's image verifies (esp_ota_set_boot_partition checks it)
  int failSelf = 0;           // bootSelf() writes that fail before one works
  int writes = 0;
  bool bootOther() override { if (!otherValid) return false; otadata = 0; writes++; return true; }
  bool bootSelf() override { if (failSelf > 0) { failSelf--; return false; } otadata = 1; writes++; return true; }
  int reset() const { return otadata; }   // the slot the next boot runs
};

static GuardIn good(uint32_t s) { return GuardIn{s, true, true, true}; }

// Runs our firmware from boot for `secs` seconds of healthy loop, then resets: the slot that boots next.
static int runThenReset(Device& d, uint32_t secs, GuardIn (*at)(uint32_t) = good) {
  SlotGuard g(d);
  g.boot();
  for (uint32_t s = 0; s <= secs; s++) g.step(at(s));
  return d.reset();
}

void boot_points_at_other_first() {
  Device d; SlotGuard g(d);
  g.boot();
  TEST_ASSERT_EQUAL(0, d.otadata);
  TEST_ASSERT(g.state() == GuardSt::Trial);
}
void crash_at_once_boots_other()     { Device d; TEST_ASSERT_EQUAL(0, runThenReset(d, 0)); }
void reset_before_confirm_is_other() { Device d; TEST_ASSERT_EQUAL(0, runThenReset(d, SlotGuard::kConfirmS - 1)); }
void healthy_for_confirm_keeps_us() {
  Device d; SlotGuard g(d); g.boot();
  for (uint32_t s = 0; s < SlotGuard::kConfirmS; s++) { g.step(good(s)); TEST_ASSERT_EQUAL(0, d.otadata); }
  g.step(good(SlotGuard::kConfirmS));
  TEST_ASSERT_EQUAL(1, d.otadata);
  TEST_ASSERT(g.state() == GuardSt::Kept);
}
void kept_then_crash_loop_reaches_other() {
  Device d;
  TEST_ASSERT_EQUAL(1, runThenReset(d, SlotGuard::kConfirmS + 5));   // a good boot: kept
  TEST_ASSERT_EQUAL(0, runThenReset(d, 30));                           // then a crash 30 s into the next boot
}
void confirm_writes_once() {
  Device d; SlotGuard g(d); g.boot();
  for (uint32_t s = 0; s < 1000; s++) g.step(good(s));
  TEST_ASSERT_EQUAL(2, d.writes);   // boot's other + one confirm: otadata is not worn every second
}
static GuardIn noWifi(uint32_t s) { return GuardIn{s, false, true, true}; }
static GuardIn noClock(uint32_t s) { return GuardIn{s, true, false, true}; }
static GuardIn noWeb(uint32_t s) { return GuardIn{s, true, true, false}; }
void each_check_holds_the_confirm() {
  Device a, b, c;
  TEST_ASSERT_EQUAL(0, runThenReset(a, 3600, noWifi));
  TEST_ASSERT_EQUAL(0, runThenReset(b, 3600, noClock));
  TEST_ASSERT_EQUAL(0, runThenReset(c, 3600, noWeb));
}
static GuardIn flaky(uint32_t s) { return GuardIn{s, s % 100 != 99, true, true}; }   // drops for one second in every 100
void a_break_restarts_the_count() {
  Device d; TEST_ASSERT_EQUAL(0, runThenReset(d, 3600, flaky));
  SlotGuard g(d); g.boot();
  for (uint32_t s = 0; s < 50; s++) g.step(good(s));
  g.step(noWeb(50));
  for (uint32_t s = 51; s < 51 + SlotGuard::kConfirmS; s++) g.step(good(s));
  TEST_ASSERT_EQUAL(0, d.otadata);
  g.step(good(51 + SlotGuard::kConfirmS));
  TEST_ASSERT_EQUAL(1, d.otadata);
}
void failed_confirm_write_retries() {
  Device d; d.failSelf = 2; SlotGuard g(d); g.boot();
  for (uint32_t s = 0; s <= SlotGuard::kConfirmS + 1; s++) g.step(good(s));
  TEST_ASSERT_EQUAL(0, d.otadata);
  g.step(good(SlotGuard::kConfirmS + 2));
  TEST_ASSERT_EQUAL(1, d.otadata);
}
void other_slot_invalid_stays_unarmed() {
  Device d; d.otherValid = false; SlotGuard g(d); g.boot();
  TEST_ASSERT(g.state() == GuardSt::Unarmed);
  for (uint32_t s = 0; s < 1000; s++) g.step(good(s));
  TEST_ASSERT_EQUAL(1, d.otadata);   // nothing better to boot: otadata keeps naming us
  TEST_ASSERT_EQUAL(0, d.writes);
}
void update_hands_over_from_kept() {
  Device d; SlotGuard g(d); g.boot();
  for (uint32_t s = 0; s <= SlotGuard::kConfirmS; s++) g.step(good(s));
  TEST_ASSERT(g.state() == GuardSt::Kept);
  TEST_ASSERT_TRUE(g.handOver());
  TEST_ASSERT_EQUAL(0, d.reset());
  for (uint32_t s = SlotGuard::kConfirmS + 1; s < 2000; s++) g.step(good(s));   // the restart is the caller's: until it
  TEST_ASSERT_EQUAL(0, d.reset());                                               // comes, nothing points back at us
  TEST_ASSERT(g.state() == GuardSt::Updated);
}
void update_hand_over_fails_when_slot_bad() {
  Device d; SlotGuard g(d); g.boot(); d.otherValid = false;
  TEST_ASSERT_FALSE(g.handOver());
}

// Both slots ours (after the first own update): A/B with the running slot known, as on the device.
struct Ab : SlotPort {
  int otadata = 1, running = 1;
  bool bootOther() override { otadata = 1 - running; return true; }
  bool bootSelf() override { otadata = running; return true; }
  void reset() { running = otadata; }
};
// One boot of `secs` healthy seconds in the slot otadata names; returns the slot the next reset starts.
static int abBoot(Ab& d, uint32_t secs, bool update = false) {
  d.reset();
  SlotGuard g(d);
  g.boot();
  for (uint32_t s = 0; s <= secs; s++) g.step(good(s));
  if (update) TEST_ASSERT_TRUE(g.handOver());   // POST /update wrote the other slot
  return d.otadata;
}
void update_then_bad_image_rolls_back_to_previous() {
  Ab d;
  TEST_ASSERT_EQUAL(1, abBoot(d, SlotGuard::kConfirmS));        // slot 1 kept
  TEST_ASSERT_EQUAL(0, abBoot(d, 600, true));                   // update into slot 0: next boot is the new image
  TEST_ASSERT_EQUAL(1, abBoot(d, 30));                          // new image fails in 30 s: back to slot 1
  TEST_ASSERT_EQUAL(1, abBoot(d, SlotGuard::kConfirmS));        // the previous image keeps itself
}
void update_then_healthy_image_is_kept() {
  Ab d;
  abBoot(d, SlotGuard::kConfirmS);
  TEST_ASSERT_EQUAL(0, abBoot(d, 600, true));
  TEST_ASSERT_EQUAL(0, abBoot(d, SlotGuard::kConfirmS));        // healthy 180 s: kept
  TEST_ASSERT_EQUAL(0, abBoot(d, SlotGuard::kConfirmS));        // and on every boot after
}
void update_during_trial_is_not_undone_by_confirm() {
  Ab d; d.reset();
  SlotGuard g(d); g.boot();
  for (uint32_t s = 0; s < 60; s++) g.step(good(s));
  TEST_ASSERT_TRUE(g.handOver());                                // update before this boot confirmed
  for (uint32_t s = 60; s < 600; s++) g.step(good(s));          // its 180 s pass: otadata stays on the new image
  TEST_ASSERT_EQUAL(0, d.otadata);
}

static bool ok(const char* s) { return httpOk(s, strlen(s)); }
void http_ok_any_1x_200() {
  TEST_ASSERT(ok("HTTP/1.0 200 OK"));   // the answer to our HTTP/1.0 probe
  TEST_ASSERT(ok("HTTP/1.1 200 OK"));
  TEST_ASSERT(ok("HTTP/1.1 200"));
}
void http_ok_rejects_others() {
  TEST_ASSERT_FALSE(ok("HTTP/1.1 404 Not Found"));
  TEST_ASSERT_FALSE(ok("HTTP/1.0 500 Internal"));
  TEST_ASSERT_FALSE(ok("HTTP/1.1 20"));
  TEST_ASSERT_FALSE(ok(""));
  TEST_ASSERT_FALSE(ok("HTTP/2.0 200 OK"));
  TEST_ASSERT_FALSE(ok("\x00\xff garbage!!"));
  TEST_ASSERT_FALSE(httpOk("HTTP/1.1 200", 11));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(boot_points_at_other_first);
  RUN_TEST(crash_at_once_boots_other);
  RUN_TEST(reset_before_confirm_is_other);
  RUN_TEST(healthy_for_confirm_keeps_us);
  RUN_TEST(kept_then_crash_loop_reaches_other);
  RUN_TEST(confirm_writes_once);
  RUN_TEST(each_check_holds_the_confirm);
  RUN_TEST(a_break_restarts_the_count);
  RUN_TEST(failed_confirm_write_retries);
  RUN_TEST(other_slot_invalid_stays_unarmed);
  RUN_TEST(update_hands_over_from_kept);
  RUN_TEST(update_hand_over_fails_when_slot_bad);
  RUN_TEST(update_then_bad_image_rolls_back_to_previous);
  RUN_TEST(update_then_healthy_image_is_kept);
  RUN_TEST(update_during_trial_is_not_undone_by_confirm);
  RUN_TEST(http_ok_any_1x_200);
  RUN_TEST(http_ok_rejects_others);
  return UNITY_END();
}
