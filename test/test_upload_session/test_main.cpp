#include <unity.h>
#include <string.h>
#include "upload_session.h"
#include "host_check.h"

// Fake of the core Updater's commit rule (Updater.cpp end()): it commits when it holds all `size`
// bytes and has no error, whatever the caller meant. Writing past size is an error.
struct FakeUpd {
  uint32_t size, have;
  bool err, committed;
  void write(uint32_t n) { if (have + n > size) err = true; else have += n; }
  void end() { committed = !err && size && have == size; size = 0; }
};

static uint8_t g_img[6000];
static const uint8_t kGood[32] = {1, 2, 3};
static const uint8_t kBad[32] = {1, 2, 4};
static UpSession g_s;
static FakeUpd g_u;

void setUp() {
  memset(g_img, 0x5A, sizeof g_img);
  const uint8_t hdr[8] = {0xE9, 1, 2, 0x40, 0x00, 0x00, 0x10, 0x40};   // entry 0x40100000
  memcpy(g_img, hdr, 8);
  g_img[sizeof g_img - 1] = 0x77;
  upReset(g_s);
  g_u = FakeUpd{};
}
void tearDown() {}

static Manifest man(uint32_t size) {
  Manifest m{};
  m.magic = kManMagic; m.fmt = kManFmt; m.seq = 40; m.size = size;
  memcpy(m.sha256, kGood, 32);
  return m;
}

// What src/net/lan_update.cpp does, against the fake: START, chunks of the given sizes from g_img, END.
static void run(uint32_t size, const uint32_t* chunks, int nc, const uint8_t* digest, bool end = true) {
  upStart(g_s, true, ManErr::Ok, man(size));
  if (g_s.st == UpSt::Writing) g_u.size = size;
  uint32_t off = 0;
  for (int i = 0; i < nc; i++) {
    int32_t w = upChunk(g_s, g_img + off, chunks[i]);
    off += chunks[i];
    if (w < 0) { if (g_u.size) g_u.end(); continue; }
    g_u.write((uint32_t)w);
  }
  if (!end) return;
  if (upEnd(g_s, digest)) {
    g_u.write(1);   // the held byte
    g_u.end();
    if (g_u.committed) upCommitted(g_s); else upFail(g_s, UpErr::Flash);
  } else if (g_u.size) {
    g_u.end();
  }
}

void ok_commits_and_holds_last_byte() {
  const uint32_t c[] = {2048, 2048, 904, 0};
  upStart(g_s, true, ManErr::Ok, man(5000));
  TEST_ASSERT_EQUAL_INT32(2048, upChunk(g_s, g_img, 2048));
  TEST_ASSERT_EQUAL_INT32(2048, upChunk(g_s, g_img + 2048, 2048));
  TEST_ASSERT_EQUAL_INT32(903, upChunk(g_s, g_img + 4096, 904));   // the last byte waits
  TEST_ASSERT_EQUAL_HEX8(g_img[4999], g_s.held);
  TEST_ASSERT_EQUAL_INT32(0, upChunk(g_s, g_img + 5000, 0));
  setUp();
  run(5000, c, 4, kGood);
  TEST_ASSERT_TRUE(g_u.committed);
  TEST_ASSERT_EQUAL(UpSt::Done, g_s.st);
  TEST_ASSERT_EQUAL_STRING("ok", upErrName(g_s));
  TEST_ASSERT_EQUAL_INT(200, upHttpCode(g_s));
  TEST_ASSERT_EQUAL_UINT32(40, g_s.seq);
}

void one_byte_last_chunk() {
  const uint32_t c[] = {2048, 1};
  run(2049, c, 2, kGood);
  TEST_ASSERT_TRUE(g_u.committed);
}

// Review Focus 1: valid manifest, image changed -> hash, no commit.
void hash_mismatch_no_commit() {
  const uint32_t c[] = {2048, 2048, 904};
  run(5000, c, 3, kBad);
  TEST_ASSERT_FALSE(g_u.committed);
  TEST_ASSERT_EQUAL_UINT32(4999, g_u.have);   // the Updater never held the whole image
  TEST_ASSERT_EQUAL_STRING("hash", upErrName(g_s));
  TEST_ASSERT_EQUAL_INT(400, upHttpCode(g_s));
}

// Review Focus 5: more or fewer bytes than the manifest says -> size, no commit.
void too_many_bytes_no_commit() {
  const uint32_t c[] = {2048, 2048, 904};
  run(4999, c, 3, kGood);
  TEST_ASSERT_FALSE(g_u.committed);
  TEST_ASSERT_EQUAL_STRING("size", upErrName(g_s));
}

void too_few_bytes_no_commit() {
  const uint32_t c[] = {2048, 2048};
  run(5000, c, 2, kGood);
  TEST_ASSERT_FALSE(g_u.committed);
  TEST_ASSERT_EQUAL_STRING("size", upErrName(g_s));
}

void empty_file_is_size() {
  run(5000, nullptr, 0, kGood);
  TEST_ASSERT_FALSE(g_u.committed);
  TEST_ASSERT_EQUAL_STRING("size", upErrName(g_s));
}

void bad_image_header_writes_nothing() {
  const uint32_t c[] = {2048, 2048, 904};
  g_img[0] = 0x1F; g_img[1] = 0x8B;   // gzip
  run(5000, c, 3, kGood);
  TEST_ASSERT_FALSE(g_u.committed);
  TEST_ASSERT_EQUAL_UINT32(0, g_u.have);
  TEST_ASSERT_EQUAL_STRING("image", upErrName(g_s));
}

// Another chip's adapter passes its own first-chunk check (src/hal/esp32/lan_update.cpp): it decides, not the ESP8266's.
static bool firstIs7(const uint8_t* b, uint32_t n) { return n > 0 && b[0] == 7; }
void adapter_image_check_decides() {
  upStart(g_s, true, ManErr::Ok, man(10), firstIs7);
  TEST_ASSERT_EQUAL(-1, upChunk(g_s, g_img, 10));   // an ESP8266 header, refused by this check
  TEST_ASSERT_EQUAL_STRING("image", upErrName(g_s));
  upReset(g_s);
  g_img[0] = 7;
  upStart(g_s, true, ManErr::Ok, man(10), firstIs7);
  TEST_ASSERT_EQUAL(9, upChunk(g_s, g_img, 10));
}

// Review Focus 3: the connection drops mid-way: the caller aborts, nothing committed.
void aborted_mid_way_no_commit() {
  const uint32_t c[] = {2048};
  run(5000, c, 1, kGood, false);
  upFail(g_s, UpErr::Aborted);
  g_u.end();
  TEST_ASSERT_FALSE(g_u.committed);
  TEST_ASSERT_EQUAL_STRING("aborted", upErrName(g_s));
}

// Review Focus 4: header or manifest wrong -> nothing to write at all.
void header_missing_403() {
  upStart(g_s, false, ManErr::Ok, man(5000));
  TEST_ASSERT_EQUAL_INT32(-1, upChunk(g_s, g_img, 2048));
  TEST_ASSERT_FALSE(upEnd(g_s, kGood));
  TEST_ASSERT_EQUAL_STRING("header", upErrName(g_s));
  TEST_ASSERT_EQUAL_INT(403, upHttpCode(g_s));
}

void manifest_errors() {
  upStart(g_s, true, ManErr::Magic, man(5000));
  TEST_ASSERT_EQUAL_INT32(-1, upChunk(g_s, g_img, 2048));
  TEST_ASSERT_EQUAL_STRING("magic", upErrName(g_s));
  TEST_ASSERT_EQUAL_INT(400, upHttpCode(g_s));
  upReset(g_s);
  upStart(g_s, true, ManErr::Seq, man(5000));   // Review Focus 2
  TEST_ASSERT_EQUAL_STRING("seq", upErrName(g_s));
  TEST_ASSERT_EQUAL_INT(403, upHttpCode(g_s));
  upReset(g_s);
  upStart(g_s, true, ManErr::Base64, man(5000));   // X-Manifest missing decodes as nothing
  TEST_ASSERT_EQUAL_STRING("base64", upErrName(g_s));
  upReset(g_s);
  upStart(g_s, true, ManErr::Board, man(5000));   // lan_update.cpp: X-Board is not FW_BOARD
  TEST_ASSERT_EQUAL(UpSt::Rejected, g_s.st);
  TEST_ASSERT_EQUAL_INT32(-1, upChunk(g_s, g_img, 2048));
  TEST_ASSERT_EQUAL_STRING("board", upErrName(g_s));
  TEST_ASSERT_EQUAL_INT(400, upHttpCode(g_s));
}

void second_part_keeps_first_decision() {
  const uint32_t c[] = {2048, 2048, 904};
  run(5000, c, 3, kGood);
  upStart(g_s, true, ManErr::Ok, man(100));
  TEST_ASSERT_EQUAL(UpSt::Done, g_s.st);
  TEST_ASSERT_EQUAL_INT32(-1, upChunk(g_s, g_img, 100));
  upReset(g_s);
  upStart(g_s, true, ManErr::Magic, man(5000));
  upStart(g_s, true, ManErr::Ok, man(5000));
  TEST_ASSERT_EQUAL_STRING("magic", upErrName(g_s));
}

void first_reason_kept() {
  const uint32_t c[] = {2048, 2048, 904};
  run(5000, c, 3, kBad);
  upFail(g_s, UpErr::Aborted);
  TEST_ASSERT_EQUAL_STRING("hash", upErrName(g_s));
  upReset(g_s);
  TEST_ASSERT_EQUAL_STRING("none", upErrName(g_s));
  upFail(g_s, UpErr::NoFile);   // POST without a firmware part
  TEST_ASSERT_EQUAL_STRING("no_file", upErrName(g_s));
  TEST_ASSERT_EQUAL_INT(400, upHttpCode(g_s));
}

void flash_failure_500() {
  upStart(g_s, true, ManErr::Ok, man(5000));
  upFail(g_s, UpErr::Flash);   // Update.begin refused
  TEST_ASSERT_EQUAL_INT32(-1, upChunk(g_s, g_img, 2048));
  TEST_ASSERT_EQUAL_STRING("flash", upErrName(g_s));
  TEST_ASSERT_EQUAL_INT(500, upHttpCode(g_s));
}

// Every split of a 4100-byte image into a first chunk of 2048 and the rest in steps: the fake never
// holds all bytes before upEnd, and commits exactly when the digest matches.
void never_complete_before_end() {
  for (uint32_t step = 1; step <= 2052; step += 73) {
    for (int good = 0; good < 2; good++) {
      setUp();
      upStart(g_s, true, ManErr::Ok, man(4100));
      g_u.size = 4100;
      uint32_t off = 0, n = 2048;
      while (off < 4100) {
        if (n > 4100 - off) n = 4100 - off;
        int32_t w = upChunk(g_s, g_img + off, n);
        TEST_ASSERT_TRUE(w >= 0);
        g_u.write((uint32_t)w);
        TEST_ASSERT_TRUE(g_u.have < 4100);
        off += n; n = step;
      }
      bool ok = upEnd(g_s, good ? kGood : kBad);
      TEST_ASSERT_EQUAL(good == 1, ok);
      if (ok) g_u.write(1);
      g_u.end();
      TEST_ASSERT_EQUAL(good == 1, g_u.committed);
    }
  }
}

// DNS rebinding: a page reached as attacker.example sends that Host and is refused before any write.
void host_must_be_device_address() {
  TEST_ASSERT_TRUE(hostIsAddr("192.168.1.5", "192.168.1.5"));
  TEST_ASSERT_TRUE(hostIsAddr("192.168.1.5:80", "192.168.1.5"));
  TEST_ASSERT_FALSE(hostIsAddr("192.168.1.50", "192.168.1.5"));
  TEST_ASSERT_FALSE(hostIsAddr("192.168.1.5:8080", "192.168.1.5"));
  TEST_ASSERT_FALSE(hostIsAddr("192.168.1.5.evil.example", "192.168.1.5"));
  TEST_ASSERT_FALSE(hostIsAddr("attacker.example", "192.168.1.5"));
  TEST_ASSERT_FALSE(hostIsAddr("", "192.168.1.5"));
  TEST_ASSERT_FALSE(hostIsAddr("", ""));
  upFail(g_s, UpErr::Host);   // lan_update START: header ok, host wrong
  upStart(g_s, true, ManErr::Ok, man(4100));   // the first decision stands
  TEST_ASSERT_EQUAL_INT32(-1, upChunk(g_s, g_img, 2048));
  TEST_ASSERT_EQUAL_STRING("host", upErrName(g_s));
  TEST_ASSERT_EQUAL_INT(403, upHttpCode(g_s));
}

// mDNS: the device also answers as <deviceName>.local; exactly that name, nothing around it.
void host_may_be_device_local_name() {
  const uint8_t mac[6] = {0x5C, 0xCF, 0x7F, 0x00, 0xA1, 0xB2};
  char name[kDeviceNameCap];
  deviceName(name, mac);
  TEST_ASSERT_EQUAL_STRING("smalltv-a1b2", name);
  TEST_ASSERT_TRUE(hostIsDevice("192.168.1.5", "192.168.1.5", name));
  TEST_ASSERT_TRUE(hostIsDevice("smalltv-a1b2.local", "192.168.1.5", name));
  TEST_ASSERT_TRUE(hostIsDevice("smalltv-a1b2.local:80", "192.168.1.5", name));
  TEST_ASSERT_FALSE(hostIsDevice("smalltv-a1b2", "192.168.1.5", name));
  TEST_ASSERT_FALSE(hostIsDevice("smalltv-a1b3.local", "192.168.1.5", name));
  TEST_ASSERT_FALSE(hostIsDevice("smalltv-a1b2.local.evil.example", "192.168.1.5", name));
  TEST_ASSERT_FALSE(hostIsDevice("x.smalltv-a1b2.local", "192.168.1.5", name));
  TEST_ASSERT_FALSE(hostIsDevice("smalltv-a1b2.local:8080", "192.168.1.5", name));
  TEST_ASSERT_FALSE(hostIsDevice("attacker.example", "192.168.1.5", name));
  TEST_ASSERT_FALSE(hostIsDevice(".local", "192.168.1.5", ""));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(ok_commits_and_holds_last_byte);
  RUN_TEST(one_byte_last_chunk);
  RUN_TEST(hash_mismatch_no_commit);
  RUN_TEST(too_many_bytes_no_commit);
  RUN_TEST(too_few_bytes_no_commit);
  RUN_TEST(empty_file_is_size);
  RUN_TEST(bad_image_header_writes_nothing);
  RUN_TEST(adapter_image_check_decides);
  RUN_TEST(aborted_mid_way_no_commit);
  RUN_TEST(header_missing_403);
  RUN_TEST(host_must_be_device_address);
  RUN_TEST(manifest_errors);
  RUN_TEST(second_part_keeps_first_decision);
  RUN_TEST(first_reason_kept);
  RUN_TEST(flash_failure_500);
  RUN_TEST(never_complete_before_end);
  RUN_TEST(host_may_be_device_local_name);
  return UNITY_END();
}
