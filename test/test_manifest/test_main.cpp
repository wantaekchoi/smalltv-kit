#include <unity.h>
#include <stdio.h>
#include <string.h>
#include "manifest.h"

void setUp() {}
void tearDown() {}

static void put32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }

// The 52-byte body, then `extra` filler bytes (to build wrong lengths).
static uint32_t rawMan(uint8_t* raw, uint32_t magic, uint32_t fmt, uint32_t seq, uint32_t size, uint32_t flags, uint32_t extra = 0) {
  put32(raw, magic); put32(raw + 4, fmt); put32(raw + 8, seq); put32(raw + 12, size);
  for (int i = 0; i < 32; i++) raw[16 + i] = (uint8_t)(0xA0 + i);
  put32(raw + 48, flags);
  for (uint32_t i = 0; i < extra; i++) raw[52 + i] = (uint8_t)(0x30 + i);
  return 52 + extra;
}

static char g_b64[512];
static uint32_t b64(const uint8_t* p, uint32_t n) {
  static const char a[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  uint32_t o = 0;
  for (uint32_t i = 0; i < n; i += 3) {
    uint32_t v = (uint32_t)p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
    g_b64[o++] = a[v >> 18 & 63];
    g_b64[o++] = a[v >> 12 & 63];
    g_b64[o++] = i + 1 < n ? a[v >> 6 & 63] : '=';
    g_b64[o++] = i + 2 < n ? a[v & 63] : '=';
  }
  g_b64[o] = 0;
  return o;
}

static const uint32_t kCur = 38, kMax = 1000000;

static ManErr check(uint32_t magic, uint32_t fmt, uint32_t seq, uint32_t size, uint32_t flags, Manifest* out = nullptr) {
  uint8_t raw[64];
  Manifest dummy;
  uint32_t n = b64(raw, rawMan(raw, magic, fmt, seq, size, flags));
  return manifestCheck(g_b64, n, kCur, kMax, out ? out : &dummy);
}

void manifest_ok() {
  Manifest m{};
  TEST_ASSERT_EQUAL(ManErr::Ok, check(kManMagic, 2, 39, 413712, 0, &m));
  TEST_ASSERT_EQUAL_HEX32(kManMagic, m.magic);
  TEST_ASSERT_EQUAL_UINT32(2, m.fmt);
  TEST_ASSERT_EQUAL_UINT32(39, m.seq);
  TEST_ASSERT_EQUAL_UINT32(413712, m.size);
  TEST_ASSERT_EQUAL_UINT32(0, m.flags);
  for (int i = 0; i < 32; i++) TEST_ASSERT_EQUAL_HEX8(0xA0 + i, m.sha256[i]);
  TEST_ASSERT_EQUAL(ManErr::Ok, check(kManMagic, 2, 39, kMax, 0));   // size == maxSize
  // seq is a commit time (kit ADR-0003): plain u32, larger than any old commit count.
  uint8_t raw[64];
  uint32_t n = b64(raw, rawMan(raw, kManMagic, 2, 0xFFFFFFFFu, 1000, 0));
  TEST_ASSERT_EQUAL(ManErr::Ok, manifestCheck(g_b64, n, 1794994686u, kMax, &m));
  TEST_ASSERT_EQUAL_UINT32(0xFFFFFFFFu, m.seq);
}

void base64_bad() {
  Manifest m{};
  uint8_t raw[64];
  uint32_t n = b64(raw, rawMan(raw, kManMagic, 2, 39, 1000, 0));
  const char* cases[] = {"", "QUJ", "QU=D", "QUJD QUJD", "QUJD\n", "Q===", "QUJD-_JD"};
  for (const char* c : cases) TEST_ASSERT_EQUAL_MESSAGE(ManErr::Base64, manifestCheck(c, (uint32_t)strlen(c), kCur, kMax, &m), c);
  // "QUJDQUJD" decodes but is 6 bytes: a length error, not base64.
  TEST_ASSERT_EQUAL(ManErr::Length, manifestCheck("QUJDQUJD", 8, kCur, kMax, &m));
  g_b64[10] = '*';
  TEST_ASSERT_EQUAL(ManErr::Base64, manifestCheck(g_b64, n, kCur, kMax, &m));
  TEST_ASSERT_EQUAL(ManErr::Base64, manifestCheck(nullptr, 0, kCur, kMax, &m));
}

// Exactly 52 bytes: one short, one long, far too long (decodes past the buffer: no overrun), and a
// fmt-1 signed manifest (52 bytes + a 70-byte signature).
static ManErr withLen(uint32_t n, uint32_t fmt = 2) {
  uint8_t raw[256];
  Manifest m{};
  uint32_t len = rawMan(raw, kManMagic, fmt, 39, 1000, 0, n > 52 ? n - 52 : 0);
  return manifestCheck(g_b64, b64(raw, n < len ? n : len), kCur, kMax, &m);
}
void length_not_52() {
  TEST_ASSERT_EQUAL(ManErr::Ok, withLen(52));
  TEST_ASSERT_EQUAL(ManErr::Length, withLen(51));
  TEST_ASSERT_EQUAL(ManErr::Length, withLen(53));
  TEST_ASSERT_EQUAL(ManErr::Length, withLen(200));
  TEST_ASSERT_EQUAL(ManErr::Length, withLen(52 + 70, 1));
}

void magic_bad() { TEST_ASSERT_EQUAL(ManErr::Magic, check(0x31565453 /* 'STV1' */, 2, 39, 1000, 0)); }
void fmt_bad() {
  TEST_ASSERT_EQUAL(ManErr::Fmt, check(kManMagic, 1, 39, 1000, 0));   // the old signed layout's body alone
  TEST_ASSERT_EQUAL(ManErr::Fmt, check(kManMagic, 3, 39, 1000, 0));
  TEST_ASSERT_EQUAL(ManErr::Fmt, check(kManMagic, 0, 39, 1000, 0));
}
void flags_nonzero() { TEST_ASSERT_EQUAL(ManErr::Flags, check(kManMagic, 2, 39, 1000, 1u << 31)); }
void size_zero() { TEST_ASSERT_EQUAL(ManErr::Size, check(kManMagic, 2, 39, 0, 0)); }
void size_over_budget() {
  TEST_ASSERT_EQUAL(ManErr::Size, check(kManMagic, 2, 39, kMax + 1, 0));
  TEST_ASSERT_EQUAL(ManErr::Size, check(kManMagic, 2, 39, 0xFFFFFFFFu, 0));
}

void seq_not_newer_rejected() {
  TEST_ASSERT_EQUAL(ManErr::Seq, check(kManMagic, 2, kCur, 1000, 0));
  TEST_ASSERT_EQUAL(ManErr::Seq, check(kManMagic, 2, kCur - 1, 1000, 0));
  TEST_ASSERT_EQUAL(ManErr::Seq, check(kManMagic, 2, 0, 1000, 0));
  TEST_ASSERT_EQUAL(ManErr::Ok, check(kManMagic, 2, kCur + 1, 1000, 0));
}

void failure_keeps_out() {
  Manifest m;
  memset(&m, 0x5A, sizeof m);
  Manifest before = m;
  TEST_ASSERT_EQUAL(ManErr::Seq, check(kManMagic, 2, kCur, 1000, 0, &m));
  TEST_ASSERT_EQUAL_MEMORY(&before, &m, sizeof m);
  TEST_ASSERT_EQUAL(ManErr::Fmt, check(kManMagic, 1, 39, 1000, 0, &m));
  TEST_ASSERT_EQUAL_MEMORY(&before, &m, sizeof m);
  TEST_ASSERT_EQUAL(ManErr::Size, check(kManMagic, 2, 39, 0, 0, &m));
  TEST_ASSERT_EQUAL_MEMORY(&before, &m, sizeof m);
}

// test/data/manifest/firmware-9d0add7.b64: tools/make_manifest.py output for the smalltv build of commit
// 9d0add7 (the last signed version, seq 41), made in a clean checkout of 9d0add7 with this tool copied in
// untracked. Expected fields were measured on that firmware.bin with wc -c / shasum -a 256 /
// git rev-list --count, not taken from the tool.
#define SAMPLE_SEQ 41
#define SAMPLE_SIZE 434352
#define SAMPLE_SHA 0x6d, 0xa0, 0xe6, 0xa5, 0x2b, 0x8b, 0x0e, 0xc5, 0x7f, 0x1d, 0x32, 0x1f, 0x60, 0x43, 0x03, 0x1f, 0xfc, 0xcf, 0x77, 0x19, 0xc5, 0x4f, 0x28, 0x01, 0x98, 0x27, 0x0d, 0x99, 0xf4, 0x37, 0xe3, 0x41
void tool_sample_fields() {
  static char s[256];
  FILE* fp = fopen("test/data/manifest/firmware-9d0add7.b64", "rb");   // pio test runs from the project root
  TEST_ASSERT_NOT_NULL_MESSAGE(fp, "test/data/manifest/firmware-9d0add7.b64");
  uint32_t n = (uint32_t)fread(s, 1, sizeof s - 1, fp);
  fclose(fp);
  while (n && (s[n - 1] == '\n' || s[n - 1] == '\r')) n--;
  s[n] = 0;
  static const uint8_t kSha[32] = {SAMPLE_SHA};
  Manifest m{};
  TEST_ASSERT_EQUAL(ManErr::Ok, manifestCheck(s, n, SAMPLE_SEQ - 1, kMax, &m));
  TEST_ASSERT_EQUAL_UINT32(SAMPLE_SEQ, m.seq);
  TEST_ASSERT_EQUAL_UINT32(SAMPLE_SIZE, m.size);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(kSha, m.sha256, 32);
}

// X-Board against the build's FW_BOARD (lan_update.cpp). Made-up names: tests name no real board.
void board_match() {
  TEST_ASSERT_TRUE(manifestBoardOk("zz_a", 4, "zz_a"));
  TEST_ASSERT_TRUE(manifestBoardOk("zz_a\n", 4, "zz_a"));       // len counts, not a NUL
  TEST_ASSERT_FALSE(manifestBoardOk("zz_b", 4, "zz_a"));
  TEST_ASSERT_FALSE(manifestBoardOk("zz_a-x", 6, "zz_a"));       // longer: an env name, not the board
  TEST_ASSERT_FALSE(manifestBoardOk("zz_", 3, "zz_a"));          // prefix
  TEST_ASSERT_FALSE(manifestBoardOk("", 0, "zz_a"));             // header missing (older script)
  TEST_ASSERT_FALSE(manifestBoardOk(nullptr, 0, "zz_a"));
  TEST_ASSERT_FALSE(manifestBoardOk("zz_a", 4, nullptr));
  TEST_ASSERT_FALSE(manifestBoardOk("zz_a", 4, ""));
  TEST_ASSERT_EQUAL_STRING("board", manErrName(ManErr::Board));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(manifest_ok);
  RUN_TEST(base64_bad);
  RUN_TEST(length_not_52);
  RUN_TEST(magic_bad);
  RUN_TEST(fmt_bad);
  RUN_TEST(flags_nonzero);
  RUN_TEST(size_zero);
  RUN_TEST(size_over_budget);
  RUN_TEST(seq_not_newer_rejected);
  RUN_TEST(failure_keeps_out);
  RUN_TEST(tool_sample_fields);
  RUN_TEST(board_match);
  return UNITY_END();
}
