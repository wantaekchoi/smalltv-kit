// POST /api/asset as the SDC2 runs it: the real handlers of src/net/screen_api.cpp on a fake server and file system
// (test/support/device).
#define ESP32 1
#include "../../src/net/screen_api.cpp"
#include <unity.h>
#include "crc32.h"

static ESP8266WebServer g_srvFake;
static Screen g_scr;
static uint8_t g_scratch[4096];
static std::vector<uint8_t> g_red, g_blue;

// A 1 x 1 picture of one colour, `pad` unused bytes before the crc.
static std::vector<uint8_t> picture(uint16_t c, size_t pad) {
  std::vector<uint8_t> v = {'S', 'T', 'V', 'A', 1, 0, 1, 0, 1, 0, 1, 0, 100, 0, 1, 0, (uint8_t)c, (uint8_t)(c >> 8), 22, 0, 0, 0, 0, 0};
  v.resize(v.size() + pad);
  uint32_t k = crc32(v.data(), (uint32_t)v.size());
  for (int i = 0; i < 4; i++) v.push_back((uint8_t)(k >> (8 * i)));
  return v;
}
static uint16_t shown() { uint16_t px = 0; assetDraw(kAssetPicture, 0, 0, 0, 0, 0, {0, 0, 1, 1}, &px); return px; }

void setUp() {
  LittleFS.files.clear();
  LittleFS.open("/smalltv.fs", "w");   // our own volume
  g_srvFake = ESP8266WebServer();
  g_srvFake.headers["X-SmallTV"] = "1";
  g_srvFake.headers["Host"] = "192.0.2.10";
  screenLoad(g_scr, (char*)g_scratch);
  screenApiBegin(g_srvFake, g_scr, [] {});
  assetsLoad(g_scratch, sizeof g_scratch);
  assetRoutes(g_srvFake, [] {});
  g_red = picture(0xF800, 5000); g_blue = picture(0x001F, 5000);
}
void tearDown() {}

static void an_upload_is_shown() {
  g_srvFake.post("/api/asset", "picture", g_red.data(), g_red.size());
  TEST_ASSERT_EQUAL_STRING("{\"saved\":true}", g_srvFake.body.c_str());
  TEST_ASSERT_EQUAL_HEX16(0xF800, shown());
}

// The client goes away in the middle: the old picture is back on the screen, and the next upload is taken.
static void a_cut_upload_keeps_the_picture_and_the_next_one_works() {
  g_srvFake.post("/api/asset", "picture", g_red.data(), g_red.size());
  g_srvFake.post("/api/asset", "picture", g_blue.data(), g_blue.size() / 2, true);
  TEST_ASSERT_EQUAL_INT(0, g_srvFake.code);
  uint16_t after = shown();
  bool tmp = LittleFS.exists("/asset.tmp");
  g_srvFake.post("/api/asset", "picture", g_blue.data(), g_blue.size());
  TEST_ASSERT_EQUAL_STRING("{\"saved\":true}", g_srvFake.body.c_str());
  TEST_ASSERT_EQUAL_HEX16(0x001F, shown());
  TEST_ASSERT_EQUAL_HEX16_MESSAGE(0xF800, after, "the picture after the cut");
  TEST_ASSERT_FALSE_MESSAGE(tmp, "/asset.tmp left behind");
}

// The whole body is read inside one handleClient, so on the ESP32 every chunk feeds the 15 s loop watchdog, as the
// firmware upload does (src/hal/esp32/lan_update.cpp): 256 KB over a weak Wi-Fi takes longer.
static void every_chunk_feeds_the_loop_watchdog() {
  fake::wdtFeeds = 0;
  g_srvFake.post("/api/asset", "picture", g_red.data(), g_red.size());
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(g_red.size() / 2048 + 1, fake::wdtFeeds);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(an_upload_is_shown);
  RUN_TEST(a_cut_upload_keeps_the_picture_and_the_next_one_works);
  RUN_TEST(every_chunk_feeds_the_loop_watchdog);
  return UNITY_END();
}
