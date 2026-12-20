#include "manifest.h"

static int b64Val(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

// Standard alphabet, padded, no whitespace. Decodes the whole input (so a bad character anywhere is Base64),
// storing at most cap bytes; returns the decoded length or -1.
static int32_t b64Decode(const char* s, uint32_t n, uint8_t* out, uint32_t cap) {
  if (n == 0 || n % 4 != 0) return -1;
  uint32_t len = 0;
  for (uint32_t i = 0; i < n; i += 4) {
    bool last = i + 4 == n;
    int pad = 0;
    uint32_t acc = 0;
    for (int k = 0; k < 4; k++) {
      char c = s[i + k];
      int v;
      if (c == '=' && last && k >= 2) { pad++; v = 0; }
      else if (pad) return -1;   // a character after '='
      else if ((v = b64Val(c)) < 0) return -1;
      acc = acc << 6 | (uint32_t)v;
    }
    for (int k = 0; k < 3 - pad; k++, len++)
      if (len < cap) out[len] = (uint8_t)(acc >> (16 - 8 * k));
  }
  return (int32_t)len;
}

static uint32_t le32(const uint8_t* p) {
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

ManErr manifestCheck(const char* b64, uint32_t b64Len, uint32_t curSeq, uint32_t maxSize, Manifest* out) {
  uint8_t raw[kManLen];
  if (!b64 || !out) return ManErr::Base64;
  int32_t n = b64Decode(b64, b64Len, raw, kManLen);
  if (n < 0) return ManErr::Base64;
  if ((uint32_t)n != kManLen) return ManErr::Length;
  Manifest m;
  m.magic = le32(raw);
  m.fmt = le32(raw + 4);
  m.seq = le32(raw + 8);
  m.size = le32(raw + 12);
  for (int i = 0; i < 32; i++) m.sha256[i] = raw[16 + i];
  m.flags = le32(raw + 48);
  if (m.magic != kManMagic) return ManErr::Magic;
  if (m.fmt != kManFmt) return ManErr::Fmt;
  if (m.flags != 0) return ManErr::Flags;
  if (m.size == 0 || m.size > maxSize) return ManErr::Size;
  if (m.seq <= curSeq) return ManErr::Seq;
  *out = m;
  return ManErr::Ok;
}

const char* manErrName(ManErr e) {
  switch (e) {
    case ManErr::Ok: return "ok";
    case ManErr::Base64: return "base64";
    case ManErr::Length: return "length";
    case ManErr::Magic: return "magic";
    case ManErr::Fmt: return "fmt";
    case ManErr::Flags: return "flags";
    case ManErr::Size: return "size";
    case ManErr::Seq: return "seq";
    case ManErr::Board: return "board";
  }
  return "?";
}

bool manifestBoardOk(const char* sent, uint32_t len, const char* mine) {   // no libc here (wasm build)
  if (!sent || !mine || len == 0) return false;
  uint32_t i = 0;
  for (; i < len; i++)
    if (mine[i] == 0 || sent[i] != mine[i]) return false;
  return mine[i] == 0;
}
