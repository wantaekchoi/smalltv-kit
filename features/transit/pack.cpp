#include "pack.h"
#include "crc32.h"

namespace {
int32_t le32(const uint8_t* p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }
uint16_t le16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
}  // namespace

const char* packHead(const uint8_t* head, uint32_t fileB, PackHead* out) {
  if (head[0] != 'S' || head[1] != 'T' || head[2] != 'V' || head[3] != 'A') return "magic";
  if (head[4] != kPackFormat) return "format";
  PackHead h{};
  h.flags = head[5]; h.v = le16(head + 6); h.latE6 = le32(head + 8); h.lonE6 = le32(head + 12);
  h.pathE = le32(head + 16); h.pathN = le32(head + 20); h.hdg = (int16_t)le16(head + 24);
  h.routes = head[26]; h.labels = head[27]; h.stops = le16(head + 28); h.pts = le16(head + 30); h.board = head[32];
  if (!h.v || h.routes > kRouteMax || h.labels > kLabelMax || h.stops > kStopMax || h.pts > kPtMax || h.board > kBoardMax ||
      h.latE6 < -90000000 || h.latE6 > 90000000 || h.lonE6 < -180000000 || h.lonE6 > 180000000 || h.hdg < 0 || h.hdg > 359)
    return "range";
  if (fileB && (fileB < packTablesOff() + packTablesB(h) + 4 || fileB > kPackMaxB)) return "size";
  *out = h;
  return "ok";
}

void PackCheck::add(const uint8_t* p, uint32_t n) {
  for (uint32_t i = 0; i < n; i++, got++) {   // byte by byte: chunk edges may fall anywhere
    if (got > kPackMaxB) continue;
    if (got < kPackHeadB) head[got] = p[i];
    if (got >= 4) crc = crc32Add(crc, &tail[got % 4], 1);   // a byte joins the crc once 4 newer ones have come
    tail[got % 4] = p[i];
  }
}

const char* PackCheck::end(PackHead* out) const {
  if (got < kPackHeadB + 4 || got > kPackMaxB) return "size";
  PackHead h{};
  const char* e = packHead(head, got, &h);
  if (e[0] != 'o') return e;
  uint8_t c[4];
  for (int k = 0; k < 4; k++) c[k] = tail[(got + k) % 4];   // oldest first
  if ((uint32_t)le32(c) != crc) return "crc";
  *out = h;
  return "ok";
}

uint32_t packTables(TransitState& s, const PackHead& h, const uint8_t* t) {
  s.v = h.v;
  s.nRoute = h.routes; s.nStop = (uint8_t)h.stops; s.nPt = h.pts; s.nBoard = h.board; s.nLabel = h.labels;
  for (uint8_t i = 0; i < h.routes; i++, t += 6)
    s.route[i] = {t[0], t[1], le16(t + 2), le16(t + 4)};
  for (uint8_t i = 0; i < h.routes; i++, t += 4) {
    bool ok = t[0] + t[1] <= h.stops;
    s.rStop0[i] = ok ? t[0] : 0;
    s.rStopN[i] = ok ? t[1] : 0;
  }
  for (uint8_t i = 0; i < h.stops; i++, t += 4)
    s.stop[i] = {le16(t) < h.pts ? le16(t) : (uint16_t)0xFFFF, t[2], t[3]};
  for (uint16_t i = 0; i < h.pts; i++, t += 6) {
    s.ptX[i] = (int16_t)le16(t); s.ptY[i] = (int16_t)le16(t + 2); s.ptM[i] = le16(t + 4);
  }
  for (uint8_t i = 0; i < h.board; i++) s.board[i] = *t++;
  uint32_t bits = 0;
  for (uint8_t i = 0; i < h.labels; i++) {
    s.labelW[i] = t[i] <= kLabelW ? t[i] : (uint8_t)kLabelW;
    bits += (uint32_t)kLabelH * ((t[i] + 7) / 8);
  }
  s.err = kTransitOk;
  return bits;
}
