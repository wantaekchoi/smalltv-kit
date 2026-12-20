#include <unity.h>
#include "fake_flash.h"
#include "boot_ledger.h"

void setUp() {}
void tearDown() {}

void fresh_sector_counts_one() {
  FakeFlash f; BootLedger b(f);
  TEST_ASSERT_EQUAL_UINT32(1, b.onBoot());
}
void three_short_boots_reach_recovery() {
  FakeFlash f; BootLedger b(f); b.onBoot(); b.onBoot();
  TEST_ASSERT_EQUAL_UINT32(BootLedger::kRecoveryAt, b.onBoot());
}
void healthy_resets_count() {
  FakeFlash f; BootLedger b(f); b.onBoot(); b.onBoot(); b.markHealthy();
  TEST_ASSERT_EQUAL_UINT32(1, b.onBoot());
}
void full_sector_goes_recovery() {
  FakeFlash f; uint32_t m = BootLedger::kBootMark;
  for (uint32_t i = 0; i < FlashPort::kWords; i++) f.write(i, &m, 1);
  BootLedger b(f);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(BootLedger::kRecoveryAt, b.onBoot());
}
void healthy_erases_when_nearly_full() {
  FakeFlash f; BootLedger b(f);
  for (int i = 0; i < 1000; i++) { b.onBoot(); }
  b.markHealthy();
  uint32_t r = 0; f.read(1, &r, 1);
  TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFF, r);
  TEST_ASSERT_EQUAL_UINT32(1, b.onBoot());
}
void torn_word_counts_as_boot() {
  FakeFlash f; BootLedger b(f); f.tearNextWrite(0x0000FFFF); b.onBoot();
  TEST_ASSERT_EQUAL_UINT32(2, b.onBoot());
}
void erase_interrupted_then_boot_does_not_hang() {
  FakeFlash f; BootLedger b(f);
  for (int i = 0; i < 1000; i++) b.onBoot();
  f.failNextEraseAfter(200); b.markHealthy();
  uint32_t n = b.onBoot();
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(1, n);
}
void partial_erase_keeps_recovery_reachable() {
  FakeFlash f; BootLedger b(f);
  for (int i = 0; i < 500; i++) { b.onBoot(); b.markHealthy(); }
  b.onBoot(); f.failNextEraseAfter(200); b.markHealthy();
  b.onBoot(); b.onBoot();
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(BootLedger::kRecoveryAt, b.onBoot());
}
void erase_interrupted_all_ones_is_fresh() {
  FakeFlash f; BootLedger b(f); b.onBoot(); f.erase();
  TEST_ASSERT_EQUAL_UINT32(1, b.onBoot());
}
void onboot_loop_is_bounded() {
  FakeFlash f; BootLedger b(f);
  for (int i = 0; i < 5000; i++) b.onBoot();
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(BootLedger::kRecoveryAt, b.onBoot());
}

// A previous firmware's data in the sector (seen on the SD Pro after the stock OTA: first boot
// went to recovery). Words that are not ours mean the sector is not a ledger: start fresh.
void foreign_full_sector_starts_fresh() {
  FakeFlash f; uint32_t w = 0x12345678u;
  for (uint32_t i = 0; i < FlashPort::kWords; i++) f.write(i, &w, 1);
  BootLedger b(f);
  TEST_ASSERT_EQUAL_UINT32(1, b.onBoot());
  TEST_ASSERT_EQUAL_UINT32(2, b.onBoot());
  TEST_ASSERT_EQUAL_UINT32(BootLedger::kRecoveryAt, b.onBoot());
}
void foreign_words_then_empty_starts_fresh() {
  FakeFlash f; const uint32_t junk[4] = {0x00000001u, 0xDEADBEEFu, 0x5A5A5A5Au, 0x00000000u};
  f.write(0, junk, 4);
  BootLedger b(f);
  TEST_ASSERT_EQUAL_UINT32(1, b.onBoot());
  uint32_t r = 0; f.read(1, &r, 1);
  TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFF, r);
}
void foreign_erase_fails_goes_recovery() {
  FakeFlash f; uint32_t w = 0x12345678u; f.write(0, &w, 1);
  f.failNextEraseAfter(0);
  BootLedger b(f);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(BootLedger::kRecoveryAt, b.onBoot());
}
// Torn writes of our own marks are ours, not foreign: they still lean toward recovery.
void torn_ok_still_counts_as_boot() {
  FakeFlash f; BootLedger b(f); b.onBoot(); f.tearNextWrite(0x0000FFFF); b.markHealthy();
  TEST_ASSERT_EQUAL_UINT32(BootLedger::kRecoveryAt, b.onBoot());
}
void torn_high_half_counts_as_boot() {
  FakeFlash f; BootLedger b(f); f.tearNextWrite(0xFFFF0000); b.onBoot();
  TEST_ASSERT_EQUAL_UINT32(2, b.onBoot());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(fresh_sector_counts_one);
  RUN_TEST(three_short_boots_reach_recovery);
  RUN_TEST(healthy_resets_count);
  RUN_TEST(full_sector_goes_recovery);
  RUN_TEST(healthy_erases_when_nearly_full);
  RUN_TEST(torn_word_counts_as_boot);
  RUN_TEST(erase_interrupted_then_boot_does_not_hang);
  RUN_TEST(partial_erase_keeps_recovery_reachable);
  RUN_TEST(erase_interrupted_all_ones_is_fresh);
  RUN_TEST(onboot_loop_is_bounded);
  RUN_TEST(foreign_full_sector_starts_fresh);
  RUN_TEST(foreign_words_then_empty_starts_fresh);
  RUN_TEST(foreign_erase_fails_goes_recovery);
  RUN_TEST(torn_ok_still_counts_as_boot);
  RUN_TEST(torn_high_half_counts_as_boot);
  return UNITY_END();
}
