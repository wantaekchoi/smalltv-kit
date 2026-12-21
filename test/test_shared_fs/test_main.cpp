#include <unity.h>
#include <string.h>
#include "shared_fs.h"

void setUp() {}
void tearDown() {}

static const uint32_t kTotal = 2555904;   // the SDC2 "spiffs" partition (docs/adr/0011)

void no_backup_is_stock_whatever_the_room() {
  TEST_ASSERT_EQUAL_STRING("stock", sharedFsName(false, kTotal, 0));
  TEST_ASSERT_EQUAL_STRING("stock", sharedFsName(false, kTotal, kTotal));
}

void backup_and_room_is_shared() {
  TEST_ASSERT_EQUAL_STRING("shared", sharedFsName(true, kTotal, 0));
  TEST_ASSERT_EQUAL_STRING("shared", sharedFsName(true, kTotal, kTotal - kSharedFreeMin));
}

void below_the_reserve_is_full() {
  TEST_ASSERT_EQUAL_STRING("shared_full", sharedFsName(true, kTotal, kTotal - kSharedFreeMin + 1));
  TEST_ASSERT_EQUAL_STRING("shared_full", sharedFsName(true, kTotal, kTotal));
  TEST_ASSERT_EQUAL_STRING("shared_full", sharedFsName(true, kTotal, kTotal + 4096));   // used > total: no wrap
  TEST_ASSERT_EQUAL_STRING("shared_full", sharedFsName(true, 0, 0));                    // info failed
}

// The largest write of ours (a picture) leaves the seller 64 KiB.
void reserve_covers_a_picture() { TEST_ASSERT_EQUAL_UINT32(65536, kSharedFreeMin - kAssetMaxFileB); }

// Our file names on the seller's volume never take a name the seller firmware reads (docs/adr/0011: its paths).
static bool sellerPath(const char* p) {
  static const char* const kPrefix[] = {"/ico/", "/ico2/", "/weather/", "/photo/", "/photo_config.json",
                                            "/theme_config.txt", "/code.jpg", "/web/", "/index"};
  static const char* const kSuffix[] = {".vlw", ".html", ".htm", ".js", ".css", ".gz", ".jpg", ".png"};
  for (const char* x : kPrefix) if (!strncmp(p, x, strlen(x))) return true;
  size_t n = strlen(p);
  for (const char* x : kSuffix) if (n >= strlen(x) && !strcmp(p + n - strlen(x), x)) return true;
  return false;
}
void our_names_are_not_the_sellers() {
  // screen_api.cpp, the settings files (the board's board.cpp), the asset slots (asset.h), the markers
  const char* ours[] = {"/screen.json", "/screen.tmp", "/smalltv-set.a", "/smalltv-set.b", "/smalltv-set.tmp",
                        "/asset.tmp", "/picture.stv", "/companion.stv", "/smalltv.fs", "/smalltv.shared"};
  TEST_ASSERT_TRUE(sellerPath("/photo_config.json"));
  TEST_ASSERT_TRUE(sellerPath("/ico2/01.jpg"));
  for (const char* p : ours) TEST_ASSERT_FALSE_MESSAGE(sellerPath(p), p);
  for (uint8_t i = 0; i < kAssetIds; i++) {   // this build's slots (generated)
    char p[24] = "/";
    strcat(strcat(p, kAssetName[i]), ".stv");
    TEST_ASSERT_FALSE_MESSAGE(sellerPath(p), p);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(no_backup_is_stock_whatever_the_room);
  RUN_TEST(backup_and_room_is_shared);
  RUN_TEST(below_the_reserve_is_full);
  RUN_TEST(reserve_covers_a_picture);
  RUN_TEST(our_names_are_not_the_sellers);
  return UNITY_END();
}
