#include <unity.h>
#include "diag_ring.h"
#include "crc32.h"

using namespace rtcmap;

void setUp() {}
void tearDown() {}

static void reseal(uint32_t w[kWords]) { w[wCrc] = crc32((const uint8_t*)w, wCrc * 4); }
static uint32_t ones(uint32_t bits) { return bits >= 32 ? 0xFFFFFFFFu : (1u << bits) - 1; }

void twenty_pushes_keep_last_16() {
  DiagRing r; r.clear();
  for (uint32_t i = 1; i <= 20; i++) r.push(i * 100, (uint8_t)i);
  TEST_ASSERT_EQUAL_UINT32(16, r.size());
  for (uint32_t i = 0; i < 16; i++) {   // most recent first: 20, 19, ..., 5
    TEST_ASSERT_EQUAL_UINT32(20 - i, r.reason(i));
    TEST_ASSERT_EQUAL_UINT32((20 - i) * 100, r.upS(i));
  }
}

void partial_and_clear() {
  DiagRing r; r.clear(); TEST_ASSERT_EQUAL_UINT32(0, r.size());
  r.push(5, 7); r.push(6, 8);
  TEST_ASSERT_EQUAL_UINT32(2, r.size());
  TEST_ASSERT_EQUAL_UINT32(8, r.reason(0)); TEST_ASSERT_EQUAL_UINT32(6, r.upS(0));
  TEST_ASSERT_EQUAL_UINT32(7, r.reason(1)); TEST_ASSERT_EQUAL_UINT32(5, r.upS(1));
  r.attempts = 3; r.clear();
  TEST_ASSERT_EQUAL_UINT32(0, r.size()); TEST_ASSERT_EQUAL_UINT32(0, r.attempts);
}

void drop_packs_reason_204_and_truncates_upS() {
  DiagRing r; r.clear();
  r.push(0x1FFFFFFu, 204);
  TEST_ASSERT_EQUAL_HEX32((204u << 24) | 0xFFFFFFu, r.items[0]);
  TEST_ASSERT_EQUAL_UINT32(204, r.reason(0)); TEST_ASSERT_EQUAL_HEX32(0xFFFFFFu, r.upS(0));
}

// Fields within each word: pairwise disjoint, OR == that word's used mask.
void fields_partition_their_words() {
  struct W { const Field* f[4]; uint32_t n, used; };
  const W words[] = {
    {{&fMagic, &fLayout}, 2, kUsedHeader},
    {{&fRst, &fExc, &fBootFlags}, 3, kUsedBoot},
    {{&fAttempts, &fHead, &fCount}, 3, kUsedWifi},
    {{&fWifiFlags}, 1, kUsedWifiFlags},
    {{&fDropReason, &fDropUpS}, 2, 0xFFFFFFFFu},
  };
  for (const W& w : words) {
    uint32_t all = 0;
    for (uint32_t i = 0; i < w.n; i++) {
      TEST_ASSERT_EQUAL_HEX32(0, all & w.f[i]->mask());
      all |= w.f[i]->mask();
    }
    TEST_ASSERT_EQUAL_HEX32(w.used, all);
  }
  // four distinct single bits OR to 0xF only if none collide
  TEST_ASSERT_EQUAL_HEX32(0xF, kSettingsDefaults | kSettingsSaveFail | kDiagReset | kExcSaved);
  TEST_ASSERT_EQUAL_HEX32(0x3, kPortalOpened | kStaEverOnline);
  TEST_ASSERT_EQUAL_HEX32(0, kPortalOpened & kStaEverOnline);
  TEST_ASSERT_TRUE(wDrops + DiagRing::kN <= wReserved2 && wCrc == kWords - 1);
}

static DiagState maxed() {
  DiagState s; s.clear();
  for (uint32_t i = 0; i < DiagRing::kN; i++) s.ring.push(0xFFFFFFu, 0xFF);
  s.ring.attempts = 0xFFFF;
  s.rst = ones(fRst.bits); s.exccause = ones(fExc.bits); s.bootFlags = ones(fBootFlags.bits);
  s.epc1 = s.excvaddr = s.softResets = 0xFFFFFFFFu; s.wifiFlags = ones(fWifiFlags.bits);
  return s;
}

void every_field_roundtrips_at_max() {
  DiagState a = maxed();
  uint32_t w[kWords]; diagStore(a, w);
  DiagState b; b.clear();
  TEST_ASSERT_TRUE(diagLoad(w, &b));
  TEST_ASSERT_EQUAL_HEX32(a.rst, b.rst); TEST_ASSERT_EQUAL_HEX32(a.exccause, b.exccause);
  TEST_ASSERT_EQUAL_HEX32(a.bootFlags, b.bootFlags); TEST_ASSERT_EQUAL_HEX32(a.epc1, b.epc1);
  TEST_ASSERT_EQUAL_HEX32(a.excvaddr, b.excvaddr); TEST_ASSERT_EQUAL_HEX32(a.softResets, b.softResets);
  TEST_ASSERT_EQUAL_HEX32(a.wifiFlags, b.wifiFlags); TEST_ASSERT_EQUAL_HEX32(0xFFFF, b.ring.attempts);
  TEST_ASSERT_EQUAL_UINT32(16, b.ring.size());
  for (uint32_t i = 0; i < 16; i++) { TEST_ASSERT_EQUAL_HEX32(0xFFFFFF, b.ring.upS(i)); TEST_ASSERT_EQUAL_UINT32(0xFF, b.ring.reason(i)); }
  for (uint32_t i = 0; i < kWords; i++)   // reserved words and spare bits stay 0
    if ((i >= wReserved1 && i < wWifi) || (i >= wReserved2 && i < wCrc)) TEST_ASSERT_EQUAL_HEX32(0, w[i]);
  TEST_ASSERT_EQUAL_HEX32(0, w[wHeader] & ~kUsedHeader); TEST_ASSERT_EQUAL_HEX32(0, w[wBoot] & ~kUsedBoot);
  TEST_ASSERT_EQUAL_HEX32(0, w[wWifi] & ~kUsedWifi);   TEST_ASSERT_EQUAL_HEX32(0, w[wWifiFlags] & ~kUsedWifiFlags);
}

void roundtrip_keeps_ring_position() {
  DiagState a; a.clear();
  for (uint32_t i = 1; i <= 19; i++) a.ring.push(i * 1000, (uint8_t)i);
  a.ring.attempts = 0x12345;   // saturates to 16 bits
  uint32_t w[kWords]; diagStore(a, w);
  DiagState b; b.clear();
  TEST_ASSERT_TRUE(diagLoad(w, &b));
  TEST_ASSERT_EQUAL_UINT32(0xFFFF, b.ring.attempts);
  b.ring.push(99, 99);
  TEST_ASSERT_EQUAL_UINT32(99, b.ring.reason(0)); TEST_ASSERT_EQUAL_UINT32(19, b.ring.reason(1));
  TEST_ASSERT_EQUAL_UINT32(5, b.ring.reason(15));
}

void bad_magic_layout_crc_rejected() {
  DiagState a; a.clear(); a.ring.push(3, 4);
  uint32_t w[kWords], t[kWords]; diagStore(a, w);
  DiagState b;
  for (uint32_t i = 0; i < kWords; i++) t[i] = w[i];
  t[wHeader] ^= 1u << fMagic.shift; reseal(t);
  TEST_ASSERT_FALSE(diagLoad(t, &b));
  for (uint32_t i = 0; i < kWords; i++) t[i] = w[i];
  t[wHeader] = (t[wHeader] & ~fLayout.mask()) | ((kLayout + 1) << fLayout.shift); reseal(t);
  TEST_ASSERT_FALSE(diagLoad(t, &b));
  for (uint32_t i = 0; i < kWords; i++) t[i] = w[i];
  t[wDrops] ^= 0x100;   // CRC now stale
  TEST_ASSERT_FALSE(diagLoad(t, &b));
  for (uint32_t i = 0; i < kWords; i++) t[i] = w[i];
  t[kWords - 2] = 1;    // reserved word is covered by the CRC too
  TEST_ASSERT_FALSE(diagLoad(t, &b));
  for (uint32_t i = 0; i < kWords; i++) t[i] = 0;   // cold RTC
  TEST_ASSERT_FALSE(diagLoad(t, &b));
  TEST_ASSERT_TRUE(diagLoad(w, &b));
}

void garbage_head_count_stay_in_range() {
  DiagState a; a.clear(); a.ring.push(1, 1);
  uint32_t w[kWords]; diagStore(a, w);
  w[wWifi] |= fHead.mask() | fCount.mask(); reseal(w);   // head 15, count 31, CRC valid
  DiagState b;
  TEST_ASSERT_TRUE(diagLoad(w, &b));
  TEST_ASSERT_TRUE(b.ring.head < DiagRing::kN);
  TEST_ASSERT_EQUAL_UINT32(16, b.ring.size());
  b.ring.push(7, 7);
  TEST_ASSERT_EQUAL_UINT32(7, b.ring.reason(0)); TEST_ASSERT_TRUE(b.ring.head < DiagRing::kN);
}

void boot_power_on_clears_everything() {
  DiagState s = maxed();
  diagBoot(&s, true, 0, 0, 0, 0);   // REASON_DEFAULT_RST
  TEST_ASSERT_EQUAL_UINT32(0, s.ring.size()); TEST_ASSERT_EQUAL_UINT32(0, s.softResets);
  TEST_ASSERT_EQUAL_HEX32(kDiagReset, s.bootFlags); TEST_ASSERT_EQUAL_HEX32(0, s.wifiFlags);
  TEST_ASSERT_EQUAL_UINT32(0, s.rst);
}

void boot_invalid_image_clears() {
  DiagState s = maxed();
  diagBoot(&s, false, 4, 0, 0, 0);
  TEST_ASSERT_EQUAL_UINT32(0, s.ring.size()); TEST_ASSERT_EQUAL_HEX32(kDiagReset, s.bootFlags);
  TEST_ASSERT_EQUAL_UINT32(4, s.rst); TEST_ASSERT_EQUAL_UINT32(1, s.softResets);
}

void boot_exception_context_survives_soft_resets() {
  DiagState s; s.clear(); s.ring.push(10, 3); s.ring.attempts = 2;
  s.bootFlags = kSettingsDefaults | kSettingsSaveFail; s.wifiFlags = kPortalOpened | kStaEverOnline;
  diagBoot(&s, true, 2, 29, 0x40201234u, 0x0000BEEFu);   // exception, StoreProhibited
  TEST_ASSERT_EQUAL_UINT32(2, s.rst); TEST_ASSERT_EQUAL_UINT32(29, s.exccause);
  TEST_ASSERT_EQUAL_HEX32(0x40201234u, s.epc1); TEST_ASSERT_EQUAL_HEX32(0xBEEFu, s.excvaddr);
  TEST_ASSERT_EQUAL_HEX32(kExcSaved, s.bootFlags);   // per-boot flags cleared
  TEST_ASSERT_EQUAL_HEX32(0, s.wifiFlags);
  TEST_ASSERT_EQUAL_UINT32(1, s.ring.size()); TEST_ASSERT_EQUAL_UINT32(2, s.ring.attempts);
  diagBoot(&s, true, 4, 0, 0, 0);                       // later soft restart
  TEST_ASSERT_EQUAL_UINT32(4, s.rst); TEST_ASSERT_EQUAL_UINT32(29, s.exccause);
  TEST_ASSERT_EQUAL_HEX32(0x40201234u, s.epc1); TEST_ASSERT_EQUAL_HEX32(kExcSaved, s.bootFlags);
  TEST_ASSERT_EQUAL_UINT32(1, s.softResets);
  diagBoot(&s, true, 2, 0x1FF, 1, 2);                   // exccause keeps 8 bits
  TEST_ASSERT_EQUAL_UINT32(0xFF, s.exccause);
}

void coalesce_keeps_original_cause() {
  DiagRing r; r.clear();
  r.push(10, 8, true);                                  // original cause
  for (uint32_t i = 0; i < 20; i++) r.push(20 + i, 201, true);   // retry noise
  TEST_ASSERT_EQUAL_UINT32(2, r.size());
  TEST_ASSERT_EQUAL_UINT32(201, r.reason(0)); TEST_ASSERT_EQUAL_UINT32(20, r.upS(0));   // first of the run kept
  TEST_ASSERT_EQUAL_UINT32(8, r.reason(1));
  r.push(100, 201, false);                              // same reason after an Online in between
  TEST_ASSERT_EQUAL_UINT32(3, r.size()); TEST_ASSERT_EQUAL_UINT32(100, r.upS(0));
  DiagRing e; e.clear(); e.push(5, 201, true);          // empty ring: coalesce still records
  TEST_ASSERT_EQUAL_UINT32(1, e.size());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(twenty_pushes_keep_last_16); RUN_TEST(partial_and_clear);
  RUN_TEST(drop_packs_reason_204_and_truncates_upS); RUN_TEST(fields_partition_their_words);
  RUN_TEST(every_field_roundtrips_at_max); RUN_TEST(roundtrip_keeps_ring_position);
  RUN_TEST(bad_magic_layout_crc_rejected); RUN_TEST(garbage_head_count_stay_in_range);
  RUN_TEST(boot_power_on_clears_everything); RUN_TEST(boot_invalid_image_clears);
  RUN_TEST(boot_exception_context_survives_soft_resets); RUN_TEST(coalesce_keeps_original_cause);
  return UNITY_END();
}
