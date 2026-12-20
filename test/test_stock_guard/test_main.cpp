#include <unity.h>
#include <string.h>
#include "stock_guard.h"

void setUp() {}
void tearDown() {}

// The device as the bootloader sees it: otadata names one slot, a reset boots it. Slot 0 is the seller's, 1 ours.
struct Device : SlotPort {
  int otadata = 1;            // the seller's updater pointed it at our slot
  bool stockValid = true;     // the seller's image verifies (esp_ota_set_boot_partition checks it)
  int failSelf = 0;           // bootSelf() writes that fail before one works
  int writes = 0;
  bool bootStock() override { if (!stockValid) return false; otadata = 0; writes++; return true; }
  bool bootSelf() override { if (failSelf > 0) { failSelf--; return false; } otadata = 1; writes++; return true; }
  int reset() const { return otadata; }   // the slot the next boot runs
};

static GuardIn good(uint32_t s) { return GuardIn{s, true, true, true}; }

// Runs our firmware from boot for `secs` seconds of healthy loop, then resets: the slot that boots next.
static int runThenReset(Device& d, uint32_t secs, GuardIn (*at)(uint32_t) = good) {
  StockGuard g(d);
  g.boot();
  for (uint32_t s = 0; s <= secs; s++) g.step(at(s));
  return d.reset();
}

void boot_points_at_stock_first() {
  Device d; StockGuard g(d);
  g.boot();
  TEST_ASSERT_EQUAL(0, d.otadata);
  TEST_ASSERT(g.state() == GuardSt::Trial);
}
void crash_at_once_boots_stock()     { Device d; TEST_ASSERT_EQUAL(0, runThenReset(d, 0)); }
void reset_before_confirm_is_stock() { Device d; TEST_ASSERT_EQUAL(0, runThenReset(d, StockGuard::kConfirmS - 1)); }
void healthy_for_confirm_keeps_us() {
  Device d; StockGuard g(d); g.boot();
  for (uint32_t s = 0; s < StockGuard::kConfirmS; s++) { g.step(good(s)); TEST_ASSERT_EQUAL(0, d.otadata); }
  g.step(good(StockGuard::kConfirmS));
  TEST_ASSERT_EQUAL(1, d.otadata);
  TEST_ASSERT(g.state() == GuardSt::Kept);
}
void kept_then_crash_loop_reaches_stock() {
  Device d;
  TEST_ASSERT_EQUAL(1, runThenReset(d, StockGuard::kConfirmS + 5));   // a good boot: kept
  TEST_ASSERT_EQUAL(0, runThenReset(d, 30));                           // then a crash 30 s into the next boot
}
void confirm_writes_once() {
  Device d; StockGuard g(d); g.boot();
  for (uint32_t s = 0; s < 1000; s++) g.step(good(s));
  TEST_ASSERT_EQUAL(2, d.writes);   // boot's stock + one confirm: otadata is not worn every second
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
  StockGuard g(d); g.boot();
  for (uint32_t s = 0; s < 50; s++) g.step(good(s));
  g.step(noWeb(50));
  for (uint32_t s = 51; s < 51 + StockGuard::kConfirmS; s++) g.step(good(s));
  TEST_ASSERT_EQUAL(0, d.otadata);
  g.step(good(51 + StockGuard::kConfirmS));
  TEST_ASSERT_EQUAL(1, d.otadata);
}
void failed_confirm_write_retries() {
  Device d; d.failSelf = 2; StockGuard g(d); g.boot();
  for (uint32_t s = 0; s <= StockGuard::kConfirmS + 1; s++) g.step(good(s));
  TEST_ASSERT_EQUAL(0, d.otadata);
  g.step(good(StockGuard::kConfirmS + 2));
  TEST_ASSERT_EQUAL(1, d.otadata);
}
void stock_slot_invalid_stays_unarmed() {
  Device d; d.stockValid = false; StockGuard g(d); g.boot();
  TEST_ASSERT(g.state() == GuardSt::Unarmed);
  for (uint32_t s = 0; s < 1000; s++) g.step(good(s));
  TEST_ASSERT_EQUAL(1, d.otadata);   // nothing better to boot: otadata keeps naming us
  TEST_ASSERT_EQUAL(0, d.writes);
}
void web_to_stock_from_kept() {
  Device d; StockGuard g(d); g.boot();
  for (uint32_t s = 0; s <= StockGuard::kConfirmS; s++) g.step(good(s));
  TEST_ASSERT(g.state() == GuardSt::Kept);
  TEST_ASSERT_TRUE(g.toStock());
  TEST_ASSERT_EQUAL(0, d.reset());
  for (uint32_t s = StockGuard::kConfirmS + 1; s < 2000; s++) g.step(good(s));   // the restart is the caller's: until it
  TEST_ASSERT_EQUAL(0, d.reset());                                               // comes, nothing points back at us
  TEST_ASSERT(g.state() == GuardSt::Leaving);
}
void web_to_stock_fails_when_slot_bad() {
  Device d; StockGuard g(d); g.boot(); d.stockValid = false;
  TEST_ASSERT_FALSE(g.toStock());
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
  RUN_TEST(boot_points_at_stock_first);
  RUN_TEST(crash_at_once_boots_stock);
  RUN_TEST(reset_before_confirm_is_stock);
  RUN_TEST(healthy_for_confirm_keeps_us);
  RUN_TEST(kept_then_crash_loop_reaches_stock);
  RUN_TEST(confirm_writes_once);
  RUN_TEST(each_check_holds_the_confirm);
  RUN_TEST(a_break_restarts_the_count);
  RUN_TEST(failed_confirm_write_retries);
  RUN_TEST(stock_slot_invalid_stays_unarmed);
  RUN_TEST(web_to_stock_from_kept);
  RUN_TEST(web_to_stock_fails_when_slot_bad);
  RUN_TEST(http_ok_any_1x_200);
  RUN_TEST(http_ok_rejects_others);
  return UNITY_END();
}
